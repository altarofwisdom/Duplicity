/* End-to-end tests on a generated corpus: real files, real decoder processes.
   Test-only tool used to create files: the ffmpeg command line (DUPLICITY_FFMPEG). */
#include "core/Compare.h"
#include "core/Serialize.h"
#include "core/TagMatch.h"
#include "decode/Decoders.h"
#include "decode/Extract.h"
#include "engine/FileOps.h"
#include "engine/Library.h"
#include <catch2/catch_test_macros.hpp>
#include <cstring>
#include <random>

using namespace duplicity;

namespace {

constexpr double kRate = 44100.0;

/* A "song": random notes with harmonics over a drum pattern. Different seeds, different music. */
juce::AudioBuffer<float> compose(unsigned seed, double seconds)
{
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    const int total = static_cast<int>(seconds * kRate);
    juce::AudioBuffer<float> out(2, total);
    out.clear();
    const double beat = 0.35 + unit(rng) * 0.25;
    for (int voice = 0; voice < 3; ++voice) {
        int position = 0;
        while (position < total) {
            const int length = static_cast<int>(kRate * beat * (1 + static_cast<int>(unit(rng) * 3)) / 2);
            const double frequency = 110.0 * std::pow(2.0, voice + static_cast<int>(unit(rng) * 24) / 12.0);
            const float level = 0.04f + unit(rng) * 0.08f;
            const float pan = unit(rng);
            for (int i = 0; i < length && position + i < total; ++i) {
                const double t = i / kRate;
                const float envelope = static_cast<float>(std::exp(-t * 3.0) * std::min(1.0, t * 200.0));
                float v = 0;
                for (int h = 1; h <= 5; ++h)
                    v += static_cast<float>(std::sin(2 * juce::MathConstants<double>::pi * frequency * h * t)) / static_cast<float>(h * h);
                out.addSample(0, position + i, v * level * envelope * (1.0f - pan * 0.5f));
                out.addSample(1, position + i, v * level * envelope * (0.5f + pan * 0.5f));
            }
            position += length;
        }
    }
    for (int start = 0; start < total; start += static_cast<int>(kRate * beat)) {
        const float level = 0.05f + unit(rng) * 0.1f;
        float low = 0;
        for (int i = 0; i < 3000 && start + i < total; ++i) {
            low = low * 0.6f + (unit(rng) - 0.5f) * 0.4f;
            const float v = low * level * 4.0f * std::exp(-i / 600.0f);
            out.addSample(0, start + i, v);
            out.addSample(1, start + i, v);
        }
    }
    return out;
}

void writeAudio(const juce::File& file, const juce::AudioBuffer<float>& audio)
{
    file.deleteFile();
    std::unique_ptr<juce::AudioFormat> format;
    if (file.hasFileExtension("flac")) format = std::make_unique<juce::FlacAudioFormat>();
    else format = std::make_unique<juce::WavAudioFormat>();
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    REQUIRE(stream != nullptr);
    auto writer = format->createWriterFor(stream, juce::AudioFormatWriterOptions {}.withSampleRate(kRate).withNumChannels(2).withBitsPerSample(16));
    REQUIRE(writer != nullptr);
    REQUIRE(writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()));
}

void run(const juce::StringArray& command)
{
    juce::ChildProcess process;
    REQUIRE(process.start(command));
    const auto output = process.readAllProcessOutput();
    process.waitForProcessToFinish(60000);
    INFO(command.joinIntoString(" ") << "\n" << output);
    REQUIRE(process.getExitCode() == 0);
}

void ffmpeg(const juce::File& in, const juce::File& out, const juce::StringArray& options)
{
    #if JUCE_WINDOWS
    const juce::String standard = "ffmpeg.exe";
   #elif JUCE_LINUX
    const juce::String standard = "/usr/bin/ffmpeg";
   #else
    const juce::String standard = "/opt/homebrew/bin/ffmpeg";
   #endif
    juce::StringArray command { juce::SystemStats::getEnvironmentVariable("DUPLICITY_FFMPEG", standard),
                                "-y", "-loglevel", "error", "-i", in.getFullPathName() };
    command.addArray(options);
    command.add(out.getFullPathName());
    run(command);
}

struct Corpus {
    juce::File root, library;
    Corpus()
    {
        root = juce::File::createTempFile("dupcorpus");
        library = root.getChildFile("music");
        REQUIRE(library.createDirectory().wasOk());
        const auto song = compose(1, 45);
        writeAudio(path("song.wav"), song);
        writeAudio(path("song.flac"), song);
        ffmpeg(path("song.wav"), path("song-aac.m4a"), { "-c:a", "aac", "-b:a", "192k" });
        ffmpeg(path("song.wav"), path("song-alac.m4a"), { "-c:a", "alac" });
        ffmpeg(path("song.wav"), path("song-128.mp3"), { "-b:a", "128k" });
        ffmpeg(path("song.wav"), path("song.opus"), { "-c:a", "libopus", "-b:a", "96k" });
        ffmpeg(path("song.wav"), path("song.wv"), { "-c:a", "wavpack" });
        ffmpeg(path("song.wav"), path("song-quiet-22k.mp3"), { "-af", "volume=-6dB", "-ar", "22050", "-b:a", "64k" });

        juce::AudioBuffer<float> delayed(2, song.getNumSamples() + static_cast<int>(5 * kRate));
        delayed.clear();
        for (int c = 0; c < 2; ++c) delayed.copyFrom(c, static_cast<int>(5 * kRate), song, c, 0, song.getNumSamples());
        writeAudio(path("song-silence.flac"), delayed);

        juce::AudioBuffer<float> edit(2, static_cast<int>(30 * kRate));
        for (int c = 0; c < 2; ++c) edit.copyFrom(c, 0, song, c, static_cast<int>(8 * kRate), edit.getNumSamples());
        writeAudio(path("song-edit.flac"), edit);

        for (unsigned seed = 2; seed <= 5; ++seed)
            writeAudio(path("other" + juce::String(seed) + ".flac"), compose(seed, 40 + seed));
        const auto shortSong = compose(9, 10);
        writeAudio(path("short.wav"), shortSong);
        ffmpeg(path("short.wav"), path("short.mp3"), { "-b:a", "128k" });
    }
    ~Corpus() { root.deleteRecursively(); }
    juce::File path(const juce::String& name) const { return library.getChildFile(name); }
};

Corpus& corpus()
{
    static Corpus c;
    return c;
}

Track extract(const juce::File& file)
{
    juce::String error;
    auto t = extractTrack(file, error);
    INFO(file.getFileName() << ": " << error);
    REQUIRE(t.has_value());
    return *t;
}

float score(const Track& a, const Track& b, Depth depth)
{
    // Same candidate search as the matcher.
    MatchOptions options;
    options.tagsOn = false;
    options.content = 0;
    options.depth = depth;
    options.durationOn = false;
    options.exhaustive = true;
    options.verify = [](const Track& x, const Track& y, int offset) {
        return verifyFiles(juce::File(juce::String::fromUTF8(x.path.c_str())), juce::File(juce::String::fromUTF8(y.path.c_str())), offset);
    };
    Matcher matcher(options);
    matcher.add(1, std::make_shared<const Track>(a));
    const auto pairs = matcher.add(2, std::make_shared<const Track>(b));
    return pairs.empty() ? 0.0f : pairs.front().content;
}

Library::Locations locations(const juce::File& data)
{
    juce::StringArray extensions;
    extensions.addTokens(audioExtensions(), false);
    return { data, data.getChildFile("Cache"), juce::File(DUPLICITY_WORKER_PATH), extensions };
}

} // namespace

TEST_CASE("REQ-DEC-001 every format decodes with the right duration")
{
    for (const auto* name : { "song.wav", "song.flac", "song-aac.m4a", "song-alac.m4a", "song-128.mp3", "song.opus", "song.wv" }) {
        const auto t = extract(corpus().path(name));
        INFO(name << " " << t.info.format << " " << t.info.duration << " s " << t.info.bitrate << " kbit/s");
        CHECK(std::abs(t.info.duration - 45.0) < 0.2);
        CHECK(t.features.frames() > 400);
    }
    CHECK(extract(corpus().path("song-aac.m4a")).info.format == "AAC");
    CHECK_FALSE(extract(corpus().path("song-aac.m4a")).info.lossless);
    CHECK(extract(corpus().path("song-alac.m4a")).info.format == "ALAC");
    CHECK(extract(corpus().path("song-alac.m4a")).info.lossless);
}

TEST_CASE("REQ-AUD-002/003 content scores")
{
    const auto original = extract(corpus().path("song.flac"));
    for (const auto depth : { Depth::basic, Depth::advanced }) {
        const char* mode = depth == Depth::basic ? "basic" : "advanced";
        for (const auto* name : { "song.wav", "song-aac.m4a", "song-128.mp3", "song.opus", "song.wv", "song-quiet-22k.mp3" }) {
            const float s = score(original, extract(corpus().path(name)), depth);
            WARN(mode << " " << name << " = " << s);
            // Opus and 64 kbit/s change the waveform much more than they change the sound.
            const bool rough = juce::String(name).endsWith(".opus") || juce::String(name).contains("22k");
            CHECK(s >= (depth == Depth::basic ? 90.0f : rough ? 65.0f : 95.0f));
        }
        for (unsigned seed = 2; seed <= 5; ++seed) {
            const float s = score(original, extract(corpus().path("other" + juce::String(seed) + ".flac")), depth);
            WARN(mode << " unrelated " << seed << " = " << s);
            CHECK(s < 40.0f);
        }
        const float silence = score(original, extract(corpus().path("song-silence.flac")), depth);
        const float edit = score(original, extract(corpus().path("song-edit.flac")), depth);
        WARN(mode << " silence = " << silence << ", edit = " << edit);
        CHECK(silence >= (depth == Depth::advanced ? 95.0f : 85.0f));
        CHECK(edit < 90.0f);
        CHECK(edit > 30.0f);
        const float tiny = score(extract(corpus().path("short.wav")), extract(corpus().path("short.mp3")), depth);
        WARN(mode << " 10 s sample = " << tiny);
        CHECK(tiny >= 90.0f);
    }
}

TEST_CASE("REQ-AUD-003 100 percent only for the same sound from start to end")
{
    auto& c = corpus();
    const auto song = compose(1, 45);
    const auto original = extract(c.path("song.flac"));
    const auto variant = [&](const juce::String& name, const juce::AudioBuffer<float>& audio) {
        const auto file = c.root.getChildFile(name);
        writeAudio(file, audio);
        return score(original, extract(file), Depth::advanced);
    };

    // Identical audio, other container: exactly 100.
    CHECK(score(original, extract(c.path("song.wav")), Depth::advanced) == 100.0f);
    CHECK(score(original, extract(c.path("song-alac.m4a")), Depth::advanced) == 100.0f);

    // Delayed by an odd number of samples: still the same sound.
    juce::AudioBuffer<float> delayed(2, song.getNumSamples() + 12347);
    delayed.clear();
    for (int ch = 0; ch < 2; ++ch) delayed.copyFrom(ch, 12347, song, ch, 0, song.getNumSamples());
    CHECK(variant("delayed.flac", delayed) >= 99.0f);

    // Something added for 8 seconds in the middle, like a vocal.
    juce::AudioBuffer<float> voice(song);
    for (int i = 0; i < static_cast<int>(8 * kRate); ++i) {
        const double t = i / kRate;
        const float v = 0.12f * static_cast<float>(std::sin(2 * juce::MathConstants<double>::pi * (440.0 + 60.0 * std::sin(5.0 * t)) * t));
        for (int ch = 0; ch < 2; ++ch) voice.addSample(ch, static_cast<int>(20 * kRate) + i, v);
    }
    const float withVoice = variant("voice.flac", voice);
    WARN("added voice = " << withVoice);
    CHECK(withVoice < 95.0f);

    // A quiet background layer everywhere, like an ambience version.
    juce::AudioBuffer<float> ambience(song);
    std::mt19937 rng(77);
    std::uniform_real_distribution<float> noise(-0.02f, 0.02f);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < ambience.getNumSamples(); ++i) ambience.addSample(ch, i, noise(rng));
    const float withAmbience = variant("ambience.flac", ambience);
    WARN("added ambience = " << withAmbience);
    CHECK(withAmbience < 95.0f);

    // A lossy copy is recognised but never called identical.
    const float lossy = score(original, extract(c.path("song-128.mp3")), Depth::advanced);
    CHECK(lossy >= 95.0f);
    CHECK(lossy < 100.0f);
    CHECK(score(original, extract(c.path("song.wav")), Depth::basic) < 100.0f);
}

TEST_CASE("REQ-ANA-002 measurements on known signals")
{
    juce::AudioBuffer<float> tone(2, static_cast<int>(3 * kRate));
    tone.clear();
    for (int i = static_cast<int>(kRate); i < 2 * static_cast<int>(kRate); ++i)
        for (int c = 0; c < 2; ++c)
            tone.setSample(c, i, 0.5f * static_cast<float>(std::sin(2 * juce::MathConstants<double>::pi * 997.31 * i / kRate)));
    const auto file = corpus().root.getChildFile("tone.wav");
    writeAudio(file, tone);
    const auto m = extract(file).measures;
    CHECK(std::abs(m.absMax - 0.5f) < 0.001f);
    CHECK(std::abs(m.absMean - 0.5f * 0.6366f / 3.0f) < 0.002f);
    CHECK(std::abs(m.minStep - 1.0f / 32768.0f) < 1e-6f);
    CHECK(std::abs(m.silence - 20) <= 1);
    CHECK(m.clipping == 0);
    CHECK(m.maxFreq > 900.0f);
    // Waveform: silence, a tone, silence; the tone is the loudest part (255), silence is at the bottom.
    CHECK(m.wavePeak[5] == 0);
    CHECK(m.wavePeak[90] == 0);
    CHECK(m.wavePeak[48] == 255);                                  // the tone holds the highest peak
    CHECK(std::abs(static_cast<int>(m.waveRms[48]) - 236) <= 4);        // a sine's RMS is 3 dB under its peak
}

TEST_CASE("REQ-SAFE-001, REQ-DEC-003, REQ-AUD-008 a full scan")
{
    auto& c = corpus();
    c.path("broken.mp3").replaceWithText("this is not audio");
    const auto data = juce::File::createTempFile("appdata");
    const auto checksum = [&] { return juce::String(c.path("song.flac").getSize()) + c.path("song.flac").getLastModificationTime().toISO8601(true); };
    const auto before = checksum();

    std::map<int, std::string> names;
    {
        Library library(locations(data));
        library.addFolder(c.library);
        REQUIRE(library.startScan(true) == juce::String());
        library.waitForScan();
        CHECK(library.progress().decoded == library.progress().total - 1);
        CHECK(library.failures().size() == 1);
        CHECK(library.failures()[0].contains("broken.mp3"));

        const auto tracks = library.tracks();
        const auto groups = buildGroups(tracks, library.pairs());
        REQUIRE_FALSE(groups.empty());
        const Group* songGroup = nullptr;
        for (const auto& g : groups) {
            if (juce::File(tracks.at(g.base).get()->path).getFileName().startsWith("song")) songGroup = &g;
            for (const auto& m : g.members) CHECK_FALSE(juce::File(tracks.at(m.id)->path).getFileName().startsWith("other"));
        }
        REQUIRE(songGroup != nullptr);
        CHECK(tracks.at(songGroup->base)->info.lossless);
        const auto marked = lowerQualityCopies(*songGroup, tracks);
        CHECK_FALSE(marked.empty());
        for (const int id : marked) {
            const auto name = juce::File(tracks.at(id)->path).getFileName();
            INFO(name << " " << tracks.at(id)->info.format << " " << tracks.at(id)->info.bitDepth);
            CHECK_FALSE((name == "song.wav" || name == "song.wv" || name == "song-alac.m4a"));
        }

        // Second scan: nothing is decoded again except the broken file.
        REQUIRE(library.startScan(true) == juce::String());
        library.waitForScan();
        CHECK(library.progress().decoded == 0);

        SECTION("export")
        {
            for (const auto* name : { "r.csv", "r.html", "r.m3u" }) {
                const auto out = c.root.getChildFile(name);
                CHECK(library.exportResults(out) == juce::String());
                CHECK(out.loadFileAsString().contains("song"));
            }
        }
        SECTION("save and open")
        {
            const auto out = c.root.getChildFile("saved.duplicity");
            const auto pairs = library.pairs().size();
            CHECK(library.saveResults(out, { songGroup->base }) == juce::String());
            library.clearResults(false);
            std::vector<int> marks;
            CHECK(library.openResults(out, marks) == juce::String());
            CHECK(library.pairs().size() == pairs);
            CHECK(marks == std::vector<int> { songGroup->base });
        }
        SECTION("move the cache")
        {
            const auto other = c.root.getChildFile("othercache");
            CHECK(library.moveCache(other, Library::ExistingCache::ask) == juce::String());
            CHECK(other.getChildFile("cache.db").existsAsFile());
            CHECK_FALSE(data.getChildFile("Cache/cache.db").exists());
            REQUIRE(library.startScan(true) == juce::String());
            library.waitForScan();
            CHECK(library.progress().decoded == 0);

            // A folder that already holds a cache is never overwritten without a choice.
            const auto third = c.root.getChildFile("thirdcache");
            third.createDirectory();
            third.getChildFile("cache.db").replaceWithText("precious");
            CHECK(library.moveCache(third, Library::ExistingCache::ask) == "exists");
            CHECK(third.getChildFile("cache.db").loadFileAsString() == "precious");
            CHECK(library.moveCache(data.getChildFile("Cache"), Library::ExistingCache::ask) == juce::String());
        }
    }
    CHECK(checksum() == before);

    // Results survive a restart.
    {
        Library again(locations(data));
        CHECK_FALSE(again.pairs().empty());
    }
    data.deleteRecursively();
}

TEST_CASE("REQ-LIB-003 the analysis list grows by appending and the revision stays the same")
{
    auto& c = corpus();
    const auto data = juce::File::createTempFile("appdata");
    Library library(locations(data));
    library.addFolder(c.library);
    REQUIRE(library.startScan(false) == juce::String());
    library.waitForScan();
    const auto all = library.analysisList();
    REQUIRE(all.size() > 2);
    CHECK(library.analysisCount() == all.size());
    CHECK(library.analysisList(0) == all);
    const auto tail = library.analysisList(2);
    REQUIRE(tail.size() == all.size() - 2);
    CHECK(tail.front() == all[2]);
    CHECK(library.analysisList(all.size()).empty());
    const auto revision = library.revision();
    REQUIRE(library.startScan(false) == juce::String());   // the same files again: nothing is added
    library.waitForScan();
    CHECK(library.analysisCount() == all.size());
    CHECK(library.progress().decoded == 0);                // nothing changed: every file comes from the cache
    auto again = library.analysisList(), first = all;   // files finish in any order
    std::sort(again.begin(), again.end());
    std::sort(first.begin(), first.end());
    CHECK(again == first);
    CHECK(library.revision() > revision);                  // the list is cleared when a scan starts
}

TEST_CASE("REQ-TAG-004 BPM, rating, key and energy are read from every tag style")
{
    auto& c = corpus();
    const auto flac = c.root.getChildFile("tagged.flac");
    ffmpeg(c.path("song.wav"), flac, { "-c:a", "flac", "-t", "2", "-metadata", "BPM=146.99", "-metadata", "RATING=3", "-metadata", "FMPS_RATING=1.0",
                                        "-metadata", "INITIALKEY=Eb", "-metadata", "ENERGYLEVEL=7", "-metadata", "GENRE=Full On",
                                        "-metadata", "KEY=eyJhbGdvcml0aG0iOjk0fQ==" });
    const auto a = readTags(flac);
    CHECK(std::abs(a.bpm - 146.99f) < 0.01f);
    CHECK(a.rating == 3);                  // RATING wins over FMPS_RATING
    CHECK(a.key == "Eb");
    CHECK(a.energy == 7);
    CHECK(a.genre == "Full On");

    const auto mp3 = c.root.getChildFile("tagged.mp3");
    ffmpeg(c.path("song.wav"), mp3, { "-b:a", "128k", "-t", "2", "-metadata", "TBPM=137.00", "-metadata", "RATING=****", "-metadata", "KEY=G#m", "-metadata", "genre=Prog Psy" });
    const auto b = readTags(mp3);
    CHECK(std::abs(b.bpm - 137.0f) < 0.01f);
    CHECK(b.rating == 4);                  // asterisks count the stars
    CHECK(b.key == "G#m");                 // plain KEY tag is used, an encoded block is not

    const auto fmps = c.root.getChildFile("fmps.flac");
    ffmpeg(c.path("song.wav"), fmps, { "-c:a", "flac", "-t", "2", "-metadata", "FMPS_RATING=0.8" });
    CHECK(readTags(fmps).rating == 4);     // 0..1 scale
    const auto fmps5 = c.root.getChildFile("fmps5.flac");
    ffmpeg(c.path("song.wav"), fmps5, { "-c:a", "flac", "-t", "2", "-metadata", "FMPS_RATING=4.0" });
    CHECK(readTags(fmps5).rating == 4);    // 0..5 scale written by some taggers
}

TEST_CASE("REQ-AUD-008 a cache entry from before the new tag fields has its tags read again")
{
    Track t;
    t.path = "/music/a.flac";
    t.features.fingerprint = { 1, 2, 3 };
    t.features.bands.assign(3 * kBands, 5);
    t.features.lastFrame = 3;
    t.tags.bpm = 140.0f;
    t.tags.rating = 4;
    auto bytes = serialize(t);
    const auto current = deserialize(bytes.data(), bytes.size());
    REQUIRE(current.has_value());
    CHECK(current->tags.current);
    CHECK(current->tags.rating == 4);

    // The same entry as version 2 wrote it: no key block, BPM, rating or energy at the end.
    const std::uint32_t old = 2;
    std::memcpy(bytes.data(), &old, sizeof(old));
    bytes.resize(bytes.size() - (sizeof(std::uint32_t) + t.tags.key.size() + sizeof(float) + 2 * sizeof(int)));
    const auto migrated = deserialize(bytes.data(), bytes.size());
    REQUIRE(migrated.has_value());
    CHECK_FALSE(migrated->tags.current);
    CHECK(migrated->features.fingerprint.size() == 3);   // the expensive part is kept
}

TEST_CASE("REQ-AUD-010 cache entries are stored compressed and older ones are compressed on request")
{
    Track t;
    t.path = "/music/a.flac";
    t.features.fingerprint.assign(4000, 0x5a5a5a5au);
    t.features.bands.assign(4000 * kBands, 7);
    t.features.lastFrame = 4000;
    t.tags.rating = 3;
    const auto raw = serialize(t);
    const auto stored = compressEntry(raw.data(), raw.size());
    CHECK_FALSE(isCompressedEntry(raw.data(), raw.size()));
    REQUIRE(isCompressedEntry(stored.data(), stored.size()));
    CHECK(stored.size() < raw.size() / 4);
    const auto back = readEntry(stored.data(), stored.size());
    REQUIRE(back.has_value());
    CHECK(back->features.bands == t.features.bands);
    CHECK(back->tags.rating == 3);
    CHECK(serialize(*back) == raw);                           // nothing lost
    CHECK_FALSE(readEntry(stored.data(), stored.size() / 2).has_value());   // a cut entry is refused

    // An entry written before compression existed is still read, and compress() stores it in the new form.
    const auto folder = juce::File::createTempFile("cachedir");
    folder.createDirectory();
    Cache cache;
    REQUIRE(cache.open(folder));
    cache.close();
    {
        Database database(folder.getChildFile(Cache::fileName));
        REQUIRE(database.isOpen());
        Statement insert(database.handle(), "INSERT INTO files (path, size, mtime, data) VALUES (?, ?, ?, ?)");
        insert.bind(1, juce::String("/music/a.flac")).bind(2, juce::int64(0)).bind(3, juce::int64(0)).bind(4, raw.data(), raw.size());
        REQUIRE(insert.run());
    }
    REQUIRE(cache.open(folder));
    const auto before = cache.sizeOnDisk();
    REQUIRE(cache.get("/music/a.flac").has_value());           // read as it is
    CHECK(cache.compress() == 1);
    CHECK(cache.compress() == 0);                              // nothing left to rewrite
    const auto again = cache.get("/music/a.flac");
    REQUIRE(again.has_value());
    CHECK(again->features.bands == t.features.bands);
    CHECK(cache.sizeOnDisk() < before);                        // the space is given back
    cache.close();
    folder.deleteRecursively();
}

TEST_CASE("REQ-PREF-005 one read at a time per drive still scans everything")
{
    auto& c = corpus();
    c.path("broken.mp3").replaceWithText("this is not audio");
    const auto data = juce::File::createTempFile("appdata");
    {
        Library library(locations(data));
        library.addFolder(c.library);
        library.setSetting("threadsOn", true);
        library.setSetting("threads", 6);
        library.setSetting("driveReadsOn", true);
        library.setSetting("driveReads", 1);
        REQUIRE(library.startScan(true) == juce::String());
        library.waitForScan();
        CHECK(library.progress().decoded == library.progress().total - 1);
        CHECK(library.failures().size() == 1);
    }
    data.deleteRecursively();
}

namespace {
struct Recorder : ScanListener {
    juce::StringArray failures;
    void trackReady(int, std::shared_ptr<const Track>) override {}
    void pairsFound(const std::vector<Pair>&) override {}
    void fileFailed(const juce::String& path, const juce::String& reason) override { failures.add(path + " " + reason); }
    void scanFinished(bool) override {}
};
} // namespace

TEST_CASE("REQ-PREF-006 the scan stops when a scanned folder is no longer reachable")
{
    auto& c = corpus();
    c.path("broken.mp3").replaceWithText("this is not audio");
    const auto gone = c.root.getChildFile("ejected-drive");   // never created: the drive vanished after the scan was requested
    const auto data = juce::File::createTempFile("appdata");
    Cache cache;
    REQUIRE(cache.open(data));
    Recorder recorder;
    ScanEngine engine(cache, recorder);
    const auto where = locations(data);
    ScanRequest request;
    request.folders = { { c.library, 0 }, { gone, 0 } };
    request.findDuplicates = false;
    request.worker = where.worker;
    request.extensions = where.extensions;
    request.threads = 1;
    REQUIRE(engine.start(request));
    engine.wait();
    bool reported = false;
    for (const auto& f : recorder.failures) reported = reported || f.contains("no longer reachable");
    CHECK(reported);
    cache.close();
    data.deleteRecursively();
}

TEST_CASE("REQ-AUD-010 an unreachable cache folder is reported, not recreated")
{
    const auto root = juce::File::createTempFile("dupcache");
    const auto data = root.getChildFile("data"), chosen = root.getChildFile("usb");
    {
        Library library(locations(data));
        REQUIRE(library.moveCache(chosen, Library::ExistingCache::ask) == juce::String());
    }
    chosen.deleteRecursively();
    Library library(locations(data));
    CHECK_FALSE(library.cacheAvailable());
    CHECK_FALSE(chosen.exists());
    library.addFolder(root);
    CHECK(library.startScan(true).contains("unreachable"));
    root.deleteRecursively();
}

TEST_CASE("REQ-RES-008/010 move never overwrites, swap exchanges folders")
{
    const auto root = juce::File::createTempFile("dupops");
    const auto a = root.getChildFile("a/one.txt"), b = root.getChildFile("b/two.txt"), taken = root.getChildFile("c/one.txt");
    for (const auto& f : { a, b, taken }) { f.getParentDirectory().createDirectory(); f.replaceWithText(f.getFullPathName()); }
    const auto contentA = a.loadFileAsString(), contentTaken = taken.loadFileAsString();

    juce::File newA, newB;
    REQUIRE(fileops::swap(a, b, newA, newB) == juce::String());
    CHECK(newA.getParentDirectory() == b.getParentDirectory());
    CHECK(newB.getParentDirectory() == a.getParentDirectory());
    CHECK(newA.loadFileAsString() == contentA);

    juce::File moved;
    REQUIRE(fileops::move(newA, taken.getParentDirectory(), moved) == juce::String());
    CHECK(moved != taken);
    CHECK(taken.loadFileAsString() == contentTaken);
    CHECK(moved.loadFileAsString() == contentA);
    root.deleteRecursively();
}

TEST_CASE("REQ-TAG-001 tags round trip leaves the audio identical")
{
    for (const auto* name : { "song.flac", "song-128.mp3", "song-aac.m4a", "song.opus", "song.wv", "song.wav" }) {
        const auto copy = corpus().root.getChildFile(juce::String("tag-") + name);
        REQUIRE(corpus().path(name).copyFileTo(copy));
        const auto before = extract(copy);
        juce::String error;
        const Tags tags { "Titre é", "Artiste", "Album", "2024", "3", "Ambient", "note" };
        INFO(name << " " << error);
        REQUIRE(writeTags(copy, tags, error));
        const auto after = extract(copy);
        CHECK(after.tags.title == "Titre é");
        CHECK(after.tags.artist == "Artiste");
        CHECK(after.features.fingerprint == before.features.fingerprint);
    }
}
