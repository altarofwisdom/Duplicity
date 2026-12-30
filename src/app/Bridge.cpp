#include "app/Bridge.h"
#include <algorithm>
#include <map>
#include <set>
#include "UiData.h"
#include "app/Platform.h"
#include "core/Dsp.h"
#include "decode/Decoders.h"
#include "decode/Extract.h"

namespace duplicity {
namespace {

juce::String fromUtf8(const std::string& s) { return juce::String::fromUTF8(s.c_str()); }

juce::var object(std::initializer_list<std::pair<const char*, juce::var>> properties)
{
    auto* o = new juce::DynamicObject();
    for (const auto& [key, value] : properties) o->setProperty(key, value);
    return juce::var(o);
}

/* DUPLICITY_DATA_DIR redirects all application data, for tests. */
Library::Locations locations()
{
    const auto override_ = juce::SystemStats::getEnvironmentVariable("DUPLICITY_DATA_DIR", {});
    juce::File data, cache;
    if (override_.isNotEmpty()) {
        data = juce::File(override_);
        cache = data.getChildFile("Cache");
    } else {
       #if JUCE_MAC
        data = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Application Support/Duplicity");
        cache = data.getChildFile("Cache");
       #elif JUCE_WINDOWS
        data = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Duplicity");
        cache = juce::File::getSpecialLocation(juce::File::windowsLocalAppData).getChildFile("Duplicity/Cache");
       #else
        data = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Duplicity");   // ~/.config
        cache = data.getChildFile("Cache");
       #endif
    }
    const auto program = juce::File::getSpecialLocation(juce::File::currentExecutableFile);
   #if JUCE_WINDOWS
    const auto worker = program.getSiblingFile("duplicity-worker.exe");
   #else
    const auto worker = program.getSiblingFile("duplicity-worker");
   #endif
    juce::StringArray extensions;
    extensions.addTokens(audioExtensions(), false);
    return { data, cache, worker, extensions };
}

std::optional<juce::WebBrowserComponent::Resource> resource(const juce::String& url)
{
    const auto name = url == "/" ? juce::String("index.html") : url.fromLastOccurrenceOf("/", false, false);
    for (int i = 0; i < UiData::namedResourceListSize; ++i) {
        if (name != UiData::originalFilenames[i]) continue;
        int size = 0;
        const char* data = UiData::getNamedResource(UiData::namedResourceList[i], size);
        const auto* bytes = reinterpret_cast<const std::byte*>(data);
        // The charset matters: WebKitGTK reads scripts as Latin-1 without it.
        const juce::String mime = juce::String(name.endsWith(".html") ? "text/html" : name.endsWith(".css") ? "text/css" : "text/javascript")
                                  + "; charset=utf-8";
        // A byte order mark decides the encoding whatever the web view assumes: WebKitGTK
        // reads these files as Latin-1 in spite of the charset above and of the page's own.
        std::vector<std::byte> content { std::byte { 0xef }, std::byte { 0xbb }, std::byte { 0xbf } };
        content.insert(content.end(), bytes, bytes + size);
        return juce::WebBrowserComponent::Resource { std::move(content), mime };
    }
    return std::nullopt;
}

std::vector<int> ids(const juce::var& v)
{
    std::vector<int> out;
    if (const auto* a = v.getArray())
        for (const auto& x : *a) out.push_back(static_cast<int>(x));
    return out;
}

/* Spectrum or sonogram data for one file, computed off the message thread. */
juce::var computePlot(const juce::File& file, int fftSize, int overlapPercent, bool sonogram)
{
    auto reader = openAudio(file);
    if (reader == nullptr) return object({ { "error", "This file cannot be decoded" } });
    fftSize = juce::jlimit(256, 16384, juce::nextPowerOfTwo(fftSize));
    const int hop = juce::jmax(1, fftSize * (100 - juce::jlimit(0, 90, overlapPercent)) / 100);
    const int channels = juce::jmin(2, static_cast<int>(reader->numChannels));
    const juce::int64 length = reader->lengthInSamples;
    const juce::int64 frames = juce::jmax<juce::int64>(1, (length - fftSize) / hop + 1);
    const int columns = static_cast<int>(juce::jmin<juce::int64>(1500, frames));
    constexpr int rows = 256;
    const int bins = fftSize / 2;

    const Fft fft(fftSize);
    const auto window = hannWindow(fftSize);
    std::vector<std::vector<float>> peak(static_cast<size_t>(channels), std::vector<float>(static_cast<size_t>(bins), 0.0f));
    auto sum = peak;
    std::vector<juce::MemoryBlock> image;
    for (int c = 0; c < channels; ++c) image.emplace_back(static_cast<size_t>(columns * rows), true);
    std::vector<int> used(static_cast<size_t>(columns), 0);

    constexpr int blockFrames = 64;
    juce::AudioBuffer<float> buffer(channels, hop * (blockFrames - 1) + fftSize);
    std::vector<std::complex<float>> work(static_cast<size_t>(fftSize));
    for (juce::int64 first = 0; first < frames; first += blockFrames) {
        buffer.clear();
        const juce::int64 start = first * hop;
        const int wanted = static_cast<int>(juce::jmin<juce::int64>(buffer.getNumSamples(), length - start));
        if (wanted > 0) reader->read(&buffer, 0, wanted, start, true, channels > 1);
        for (int k = 0; k < blockFrames && first + k < frames; ++k) {
            const int column = static_cast<int>((first + k) * columns / frames);
            for (int c = 0; c < channels; ++c) {
                const float* samples = buffer.getReadPointer(c, k * hop);
                for (int i = 0; i < fftSize; ++i) work[static_cast<size_t>(i)] = samples[i] * window[static_cast<size_t>(i)];
                fft.forward(work);
                auto* pixels = static_cast<juce::uint8*>(image[static_cast<size_t>(c)].getData());
                for (int b = 0; b < bins; ++b) {
                    const float magnitude = std::abs(work[static_cast<size_t>(b)]) * 4.0f / static_cast<float>(fftSize);
                    auto& p = peak[static_cast<size_t>(c)][static_cast<size_t>(b)];
                    p = std::max(p, magnitude);
                    sum[static_cast<size_t>(c)][static_cast<size_t>(b)] += magnitude;
                    if (sonogram) {
                        const int row = b * rows / bins;
                        const float db = juce::Decibels::gainToDecibels(magnitude, -150.0f);
                        const auto value = static_cast<juce::uint8>(juce::jlimit(0.0f, 255.0f, (db + 120.0f) * 255.0f / 120.0f));
                        auto& pixel = pixels[column * rows + row];
                        pixel = std::max(pixel, value);
                    }
                }
            }
        }
    }

    juce::Array<juce::var> list;
    for (int c = 0; c < channels; ++c) {
        if (sonogram) {
            list.add(juce::Base64::toBase64(image[static_cast<size_t>(c)].getData(), image[static_cast<size_t>(c)].getSize()));
            continue;
        }
        juce::Array<juce::var> maximum, average;
        for (int b = 0; b < bins; ++b) {
            maximum.add(juce::roundToInt(juce::Decibels::gainToDecibels(peak[static_cast<size_t>(c)][static_cast<size_t>(b)], -150.0f) * 10.0f) / 10.0);
            const float mean = sum[static_cast<size_t>(c)][static_cast<size_t>(b)] / static_cast<float>(frames);
            average.add(juce::roundToInt(juce::Decibels::gainToDecibels(mean, -150.0f) * 10.0f) / 10.0);
        }
        list.add(object({ { "max", maximum }, { "average", average } }));
    }
    return object({ { "channels", list }, { "columns", columns }, { "rows", rows }, { "nyquist", reader->sampleRate / 2.0 } });
}

} // namespace

Bridge::Bridge() : library_(std::make_unique<Library>(locations()))
{
    auto options = juce::WebBrowserComponent::Options {}
        .withBackend(juce::WebBrowserComponent::Options::Backend::webview2)
        .withWinWebView2Options(juce::WebBrowserComponent::Options::WinWebView2 {}
            .withUserDataFolder(juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("DuplicityWebView")))
        .withNativeIntegrationEnabled()
        .withKeepPageLoadedWhenBrowserIsHidden()
        .withResourceProvider([this](const juce::String& url) -> std::optional<juce::WebBrowserComponent::Resource> {
            if (url.fromLastOccurrenceOf("/", false, false).upToFirstOccurrenceOf("?", false, false) == "results.json") return resultsResource();
            return resource(url);
        })
        .withNativeFunction("api", [this](const juce::Array<juce::var>& args, Completion done) {
            handle(args.size() > 0 ? args[0].toString() : juce::String(), args.size() > 1 ? args[1] : juce::var(), std::move(done));
        });
    web_ = std::make_unique<juce::WebBrowserComponent>(options);
    addAndMakeVisible(*web_);
    web_->goToURL(juce::WebBrowserComponent::getResourceProviderRoot());
    player_.setVolume(static_cast<double>(library_->settings()["volume"]) / 100.0);
    applyAppearance();
}

void Bridge::applyAppearance() { dupplatform::setAppearance(library_->settings()["theme"].toString() != "light"); }

void Bridge::menuCommand(const juce::String& command) { web_->emitEventIfBrowserIsVisible("menu", command); }

/* The results are built on a worker thread and handed to the page as a resource: sent through a native
   call they would be escaped by the web view on the interface thread, which freezes it for seconds. */
std::optional<juce::WebBrowserComponent::Resource> Bridge::resultsResource()
{
    const std::lock_guard lock(resultsMutex_);
    return juce::WebBrowserComponent::Resource { resultsBlob_, "application/json; charset=utf-8" };
}

void Bridge::buildResults(Completion done)
{
    juce::Component::SafePointer<Bridge> safe(this);
    resultsPool_.addJob([safe, this, done = std::move(done)] {
        const auto text = juce::JSON::toString(results(), true);
        const auto* bytes = reinterpret_cast<const std::byte*>(text.toRawUTF8());
        {
            const std::lock_guard lock(resultsMutex_);
            resultsBlob_.assign(bytes, bytes + text.getNumBytesAsUTF8());
        }
        juce::MessageManager::callAsync([safe, done] {
            if (safe != nullptr) done(object({ { "ready", true } }));
        });
    });
}

juce::var Bridge::state()
{
    juce::Array<juce::var> folders;
    for (const auto& f : library_->folders())
        folders.add(object({ { "path", f.path.getFullPathName() }, { "group", f.group }, { "reachable", f.path.exists() } }));
    const auto p = library_->progress();
    dupplatform::setDockProgress(p.state == ScanState::idle || p.total == 0 ? -1 : p.done * 100 / p.total);
    juce::Array<juce::var> failures;
    for (const auto& f : library_->failures()) failures.add(f);
    const auto track = playingId_ != 0 ? library_->track(playingId_) : nullptr;
    return object({
        { "settings", library_->settings() },
        { "folders", folders },
        { "revision", library_->revision() },
        { "scan", object({ { "state", p.state == ScanState::idle ? "idle" : p.state == ScanState::paused ? "paused" : "running" },
                           { "done", p.done }, { "total", p.total }, { "failed", p.failed }, { "decoded", p.decoded },
                           { "secondsLeft", p.secondsLeft }, { "analysed", static_cast<int>(library_->analysisCount()) } }) },
        { "failures", failures },
        { "cache", object({ { "folder", library_->cacheFolder().getFullPathName() }, { "available", library_->cacheAvailable() },
                            { "isDefault", library_->cacheFolder() == locations().defaultCache }, { "size", library_->cacheSize() } }) },
        { "ignored", library_->ignoredCount() },
        { "player", object({ { "id", playingId_ }, { "playing", player_.playing() }, { "position", player_.position() },
                             { "duration", track ? player_.duration() : 0.0 } }) },
    });
}

juce::var Bridge::trackJson(int id, const Track& t, const std::vector<ScanFolder>& folders) const
{
    const juce::File file(fromUtf8(t.path));
    int group = 0;
    for (const auto& f : folders)
        if (file == f.path || file.isAChildOf(f.path)) group = f.group;
    juce::Array<juce::var> spectrum;
    for (const auto v : t.measures.spectrum) spectrum.add(v / 255.0);
    juce::Array<juce::var> wavePeak, waveRms;
    for (const auto v : t.measures.wavePeak) wavePeak.add(juce::roundToInt(v / 255.0 * 100.0) / 100.0);
    for (const auto v : t.measures.waveRms) waveRms.add(juce::roundToInt(v / 255.0 * 100.0) / 100.0);
    return object({
        { "id", id }, { "filename", file.getFileName() }, { "folder", file.getParentDirectory().getFullPathName() },
        { "title", fromUtf8(t.tags.title) }, { "artist", fromUtf8(t.tags.artist) }, { "album", fromUtf8(t.tags.album) },
        { "year", fromUtf8(t.tags.year) }, { "track", fromUtf8(t.tags.track) }, { "genre", fromUtf8(t.tags.genre) },
        { "comment", fromUtf8(t.tags.comment) }, { "bpm", juce::roundToInt(t.tags.bpm * 10.0f) / 10.0 }, { "rating", t.tags.rating },
        { "key", fromUtf8(t.tags.key) }, { "energy", t.tags.energy }, { "format", fromUtf8(t.info.format) }, { "lossless", t.info.lossless },
        { "bitrate", t.info.bitrate }, { "duration", juce::roundToInt(t.info.duration) },
        { "size", juce::roundToInt(static_cast<double>(t.size) / 10000.0) / 100.0 },
        { "date", juce::Time(t.mtime).formatted("%Y-%m-%d") }, { "mtime", static_cast<double>(t.mtime) }, { "samplerate", t.info.sampleRate },
        { "channels", t.info.channels == 1 ? "Mono" : "Stereo" }, { "group", group ? "#" + juce::String(group) : juce::String() },
        { "clipping", t.measures.clipping }, { "silence", t.measures.silence },
        { "absmean", juce::roundToInt(t.measures.absMean * 1000.0f) / 1000.0 },
        { "absmax", juce::roundToInt(t.measures.absMax * 1000.0f) / 1000.0 },
        { "minstep", juce::roundToInt(t.measures.minStep * 1.0e6f) / 1.0e6 },
        { "maxfreq", juce::roundToInt(t.measures.maxFreq) }, { "clicks", t.measures.clicks }, { "spectrogram", spectrum }, { "wavePeak", wavePeak }, { "waveRms", waveRms },
    });
}

juce::var Bridge::results()
{
    const auto tracks = library_->tracks();
    const auto folders = library_->folders();
    juce::Array<juce::var> groups, preselected, lower, flat, analysis;
    for (const auto& g : buildGroups(tracks, library_->pairs())) {
        juce::Array<juce::var> members;
        for (const auto& m : g.members) {
            auto json = trackJson(m.id, *tracks.at(m.id), folders);
            if (m.content >= 0) json.getDynamicObject()->setProperty("content", static_cast<int>(m.content));   // never rounded up
            if (m.tags >= 0) json.getDynamicObject()->setProperty("tags", juce::roundToInt(m.tags));
            members.add(json);
        }
        groups.add(object({ { "base", trackJson(g.base, *tracks.at(g.base), folders) }, { "dups", members } }));
        for (const int id : lowerQualityCopies(g, tracks)) preselected.add(id);
        for (const int id : lowerQualityCopies(g, tracks, 95.0f, false)) lower.add(id);
    }
    if (static_cast<bool>(library_->settings()["flat"])) {
        // Flat mode: every file is an entry of its own, with all the files it was found a duplicate of.
        std::map<int, std::vector<std::pair<int, const Pair*>>> neighbours;
        const auto pairs = library_->pairs();
        for (const auto& p : pairs) {
            if (!tracks.count(p.a) || !tracks.count(p.b)) continue;
            neighbours[p.a].push_back({ p.b, &p });
            neighbours[p.b].push_back({ p.a, &p });
        }
        std::set<int> seen;
        for (const auto& g : buildGroups(tracks, pairs)) {
            std::vector<int> order { g.base };
            for (const auto& m : g.members) order.push_back(m.id);
            for (const int id : order) {
                if (!seen.insert(id).second || neighbours[id].empty()) continue;
                auto list = neighbours[id];
                std::sort(list.begin(), list.end(), [](const auto& x, const auto& y) { return x.second->content > y.second->content; });
                juce::Array<juce::var> dups;
                for (const auto& [other, pair] : list) {
                    auto json = trackJson(other, *tracks.at(other), folders);
                    if (pair->content >= 0) json.getDynamicObject()->setProperty("content", static_cast<int>(pair->content));
                    if (pair->tags >= 0) json.getDynamicObject()->setProperty("tags", juce::roundToInt(pair->tags));
                    dups.add(json);
                }
                flat.add(object({ { "base", trackJson(id, *tracks.at(id), folders) }, { "dups", dups } }));
            }
        }
    }
    for (const int id : library_->analysisList()) {
        const auto it = tracks.find(id);
        if (it != tracks.end()) analysis.add(trackJson(id, *it->second, folders));
    }
    return object({ { "revision", library_->revision() }, { "groups", groups }, { "preselected", preselected }, { "lowerQuality", lower }, { "flat", flat }, { "analysis", analysis } });
}

void Bridge::choose(const juce::String& title, const juce::File& start, const juce::String& filter, int flags,
                    std::function<void(juce::Array<juce::File>)> then)
{
    chooser_ = std::make_unique<juce::FileChooser>(title, start, filter);
    chooser_->launchAsync(flags, [then = std::move(then)](const juce::FileChooser& c) { then(c.getResults()); });
}

void Bridge::plot(const juce::var& p, Completion done)
{
    const auto track = library_->track(static_cast<int>(p["id"]));
    if (!track) return done(object({ { "error", "File not found" } }));
    const juce::File file(fromUtf8(track->path));
    const int fft = p["fftSize"], overlap = p["overlap"];
    const bool sonogram = p["sonogram"];
    juce::Component::SafePointer<Bridge> safe(this);
    background_.addJob([safe, file, fft, overlap, sonogram, done = std::move(done)] {
        auto data = computePlot(file, fft, overlap, sonogram);
        juce::MessageManager::callAsync([safe, data, done] {
            if (safe != nullptr) done(data);
        });
    });
}

void Bridge::handle(const juce::String& method, const juce::var& p, Completion done)
{
    const auto reply = [&](const juce::String& error) { done(object({ { "error", error } })); };
    const auto fileOf = [this](const juce::var& v) {
        if (v["path"].toString().isNotEmpty()) return juce::File(v["path"].toString());
        const auto t = library_->track(static_cast<int>(v["id"]));
        return t ? juce::File(fromUtf8(t->path)) : juce::File();
    };
    using Chooser = juce::FileBrowserComponent;
    const auto home = juce::File::getSpecialLocation(juce::File::userMusicDirectory);

    if (method == "state") return done(state());
    if (method == "results") return buildResults(std::move(done));
    if (method == "analysisTail") {
        const auto tracks = library_->tracks();
        const auto folders = library_->folders();
        juce::Array<juce::var> rows;
        for (const int id : library_->analysisList(static_cast<size_t>(static_cast<int>(p["from"]))))
            if (const auto it = tracks.find(id); it != tracks.end()) rows.add(trackJson(id, *it->second, folders));
        return done(object({ { "revision", library_->revision() }, { "rows", rows } }));
    }
    if (method == "setSetting") {
        library_->setSetting(p["key"].toString(), p["value"]);
        if (p["key"].toString() == "volume") player_.setVolume(static_cast<double>(p["value"]) / 100.0);
        if (p["key"].toString() == "theme") applyAppearance();
        return done(state());
    }
    if (method == "resetSettings") { library_->resetSettings(); applyAppearance(); return done(state()); }

    if (method == "addFolders")
        return choose("Add folders", home, "*", Chooser::openMode | Chooser::canSelectDirectories | Chooser::canSelectMultipleItems,
                      [this, done](juce::Array<juce::File> chosen) {
                          for (const auto& f : chosen) library_->addFolder(f);
                          done(state());
                      });
    if (method == "addFolder") { library_->addFolder(juce::File(p["path"].toString())); return done(state()); }
    if (method == "removeFolder") { library_->removeFolder(juce::File(p["path"].toString())); return done(state()); }
    if (method == "clearFolders") { library_->clearFolders(); return done(state()); }
    if (method == "setFolderGroup") { library_->setFolderGroup(juce::File(p["path"].toString()), p["group"]); return done(state()); }
    if (method == "chooseFolder")
        return choose(p["title"].toString(), home, "*", Chooser::openMode | Chooser::canSelectDirectories,
                      [done](juce::Array<juce::File> chosen) { done(chosen.isEmpty() ? juce::String() : chosen[0].getFullPathName()); });
    if (method == "listFolder") {
        juce::Array<juce::var> list;
        const juce::File folder(p["path"].toString());
        juce::StringArray extensions;
        extensions.addTokens(audioExtensions(), false);
        for (const auto& f : folder.findChildFiles(juce::File::findFiles, false))
            if (extensions.contains(f.getFileExtension().substring(1), true) && !f.getFileName().startsWith("._"))
                list.add(object({ { "name", f.getFileName() }, { "path", f.getFullPathName() },
                                  { "modified", f.getLastModificationTime().formatted("%Y-%m-%d") },
                                  { "size", juce::roundToInt(static_cast<double>(f.getSize()) / 10000.0) / 100.0 } }));
        return done(list);
    }

    if (method == "trace") { library_->note(p["text"].toString()); return reply({}); }

    if (method == "startScan") {
        std::vector<ScanFolder> only;
        if (const auto* paths = p["paths"].getArray())
            for (const auto& path : *paths) only.push_back({ juce::File(path.toString()), 0 });
        if (const auto* list = p["ids"].getArray())
            for (const auto& id : *list)
                if (const auto t = library_->track(static_cast<int>(id))) only.push_back({ juce::File(fromUtf8(t->path)), 0 });
        return reply(library_->startScan(!static_cast<bool>(p["analysis"]), only));
    }
    if (method == "pauseScan") { library_->pauseScan(p["paused"]); return done(state()); }
    if (method == "stopScan") { library_->stopScan(); return done(state()); }

    if (method == "trash") return reply(library_->trash(ids(p["ids"])));
    if (method == "move") return reply(library_->move(ids(p["ids"]), juce::File(p["destination"].toString())));
    if (method == "swap") return reply(library_->swap(p["a"], p["b"]));
    if (method == "ignore") { library_->ignore(ids(p["ids"])); return reply({}); }
    if (method == "clearIgnores") { library_->clearIgnores(); return done(state()); }
    if (method == "clearResults") { library_->clearResults(p["analysis"]); return reply({}); }
    if (method == "reveal") { fileOf(p).revealToUser(); return reply({}); }
    if (method == "openExternal") { fileOf(p).startAsProcess(); return reply({}); }

    if (method == "saveTags") {
        const auto t = p["tags"];
        const Tags tags { t["title"].toString().toStdString(), t["artist"].toString().toStdString(), t["album"].toString().toStdString(),
                          t["year"].toString().toStdString(), t["track"].toString().toStdString(), t["genre"].toString().toStdString(),
                          t["comment"].toString().toStdString() };
        if (static_cast<int>(p["id"]) == playingId_) player_.stop();
        return reply(library_->editTags(p["id"], tags, p["filename"].toString(), writeTags));
    }

    if (method == "play") {
        const auto file = fileOf(p);
        const auto error = player_.load(file);
        if (error.isEmpty()) playingId_ = p["id"];
        return reply(error);
    }
    if (method == "playerToggle") { player_.toggle(); return done(state()); }
    if (method == "playerSeek") { player_.seek(p["seconds"]); return done(state()); }
    if (method == "playerStop") { player_.stop(); playingId_ = 0; return done(state()); }
    if (method == "plot") return plot(p, std::move(done));

    if (method == "compressCache") {
        juce::Component::SafePointer<Bridge> safe(this);
        background_.addJob([safe, this, done = std::move(done)] {
            const int count = library_->compressCache();
            juce::MessageManager::callAsync([safe, count, done] {
                if (safe != nullptr) done(object({ { "count", count }, { "error", count < 0 ? "Stop the scan before compressing the cache" : "" } }));
            });
        });
        return;
    }
    if (method == "clearCache") { library_->clearCache(); return done(state()); }
    if (method == "retryCache") return reply(library_->retryCache());
    if (method == "moveCache") {
        const auto mode = p["existing"].toString();
        const auto existing = mode == "use" ? Library::ExistingCache::use
                            : mode == "replace" ? Library::ExistingCache::replace : Library::ExistingCache::ask;
        const auto destination = p["destination"].toString().isEmpty() ? locations().defaultCache : juce::File(p["destination"].toString());
        return reply(library_->moveCache(destination, existing));
    }

    if (method == "export") {
        const auto extension = p["format"].toString();
        return choose("Export results", home.getChildFile("duplicity-results." + extension), "*." + extension,
                      Chooser::saveMode | Chooser::canSelectFiles | Chooser::warnAboutOverwriting,
                      [this, done, extension](juce::Array<juce::File> chosen) {
                          done(object({ { "error", chosen.isEmpty() ? juce::String()
                                                  : library_->exportResults(chosen[0].withFileExtension(extension)) } }));
                      });
    }
    if (method == "save") {
        const auto marked = ids(p["marked"]);
        if (!static_cast<bool>(p["as"]) && resultsFile_ != juce::File())
            return reply(library_->saveResults(resultsFile_, marked));
        return choose("Save results", home.getChildFile("results.duplicity"), "*.duplicity",
                      Chooser::saveMode | Chooser::canSelectFiles | Chooser::warnAboutOverwriting,
                      [this, done, marked](juce::Array<juce::File> chosen) {
                          juce::String error;
                          if (!chosen.isEmpty()) {
                              resultsFile_ = chosen[0].withFileExtension("duplicity");
                              error = library_->saveResults(resultsFile_, marked);
                          }
                          done(object({ { "error", error } }));
                      });
    }
    if (method == "open")
        return choose("Open results", home, "*.duplicity", Chooser::openMode | Chooser::canSelectFiles,
                      [this, done](juce::Array<juce::File> chosen) {
                          std::vector<int> marked;
                          juce::String error;
                          if (!chosen.isEmpty()) {
                              error = library_->openResults(chosen[0], marked);
                              if (error.isEmpty()) resultsFile_ = chosen[0];
                          }
                          juce::Array<juce::var> list;
                          for (const int id : marked) list.add(id);
                          done(object({ { "error", error }, { "opened", !chosen.isEmpty() && error.isEmpty() }, { "marked", list } }));
                      });

    // Interface tests: DUPLICITY_UI_TEST names a script run once the page is ready.
    if (method == "ready") {
        const bool drops = dupplatform::passFileDropsToWindow(*this);
        const auto script = juce::SystemStats::getEnvironmentVariable("DUPLICITY_UI_TEST", {});
        if (script.isNotEmpty()) web_->evaluateJavascript(juce::File(script).loadFileAsString());
        return done(object({ { "dropsReachWindow", drops } }));
    }
    if (method == "testDone") {
        const auto out = juce::SystemStats::getEnvironmentVariable("DUPLICITY_UI_TEST_OUT", {});
        if (out.isNotEmpty()) {
            juce::File(out).replaceWithText(p["result"].toString());
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }
        return reply({});
    }

    reply("Unknown method: " + method);
}

} // namespace duplicity
