#include "engine/Library.h"
#include "core/Serialize.h"
#include "engine/FileOps.h"
#include <algorithm>
#include <sqlite3.h>

namespace duplicity {
namespace {

juce::String fromUtf8(const std::string& s) { return juce::String::fromUTF8(s.c_str()); }

juce::var defaultSettings()
{
    auto* o = new juce::DynamicObject();
    o->setProperty("tagsOn", true);
    o->setProperty("tags", 75);
    o->setProperty("contentOn", true);
    o->setProperty("content", 75);
    o->setProperty("depth", "advanced");
    o->setProperty("durationOn", true);
    o->setProperty("duration", 70);
    o->setProperty("exhaustive", false);
    o->setProperty("moveOn", false);
    o->setProperty("moveFolder", juce::File::getSpecialLocation(juce::File::userMusicDirectory).getChildFile("Duplicates").getFullPathName());
    o->setProperty("confirmDelete", true);
    o->setProperty("threadsOn", false);
    o->setProperty("threads", 4);
    o->setProperty("driveReadsOn", false);
    o->setProperty("driveReads", 2);
    o->setProperty("flat", false);
    o->setProperty("internalPlayer", true);
    o->setProperty("preselect", true);
    o->setProperty("volume", 80);
    o->setProperty("theme", "dark");
    o->setProperty("layout", "");   // table columns and sorting
    return juce::var(o);
}

juce::String csv(const juce::String& s) { return "\"" + s.replace("\"", "\"\"") + "\""; }
juce::String html(const juce::String& s)
{
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace("\"", "&quot;");
}

} // namespace

Library::Library(Locations locations) : locations_(std::move(locations)), engine_(cache_, *this)
{
    locations_.data.createDirectory();
    db_ = std::make_unique<Database>(locations_.data.getChildFile("duplicity.db"));
    db_->exec("CREATE TABLE IF NOT EXISTS settings (key TEXT PRIMARY KEY, value TEXT)");
    db_->exec("CREATE TABLE IF NOT EXISTS folders (path TEXT PRIMARY KEY, grp INTEGER)");
    db_->exec("CREATE TABLE IF NOT EXISTS ignores (a TEXT, b TEXT, PRIMARY KEY (a, b))");
    db_->exec("CREATE TABLE IF NOT EXISTS session_tracks (id INTEGER PRIMARY KEY, path TEXT, analysis INTEGER)");
    db_->exec("CREATE TABLE IF NOT EXISTS session_pairs (a INTEGER, b INTEGER, content REAL, tags REAL)");
    {
        Statement s(db_->handle(), "SELECT a, b FROM ignores");
        while (s.row()) ignores_.insert({ s.text(0), s.text(1) });
    }
    retryCache();
    restoreSession();
}

Library::~Library()
{
    engine_.stop();
    saveSession();
}

// ---- settings --------------------------------------------------------------

juce::String Library::readValue(const juce::String& key) const
{
    const std::lock_guard lock(mutex_);
    Statement s(db_->handle(), "SELECT value FROM settings WHERE key = ?");
    s.bind(1, key);
    return s.row() ? s.text(0) : juce::String();
}

void Library::writeValue(const juce::String& key, const juce::String& value)
{
    const std::lock_guard lock(mutex_);
    Statement s(db_->handle(), "INSERT OR REPLACE INTO settings (key, value) VALUES (?, ?)");
    s.bind(1, key).bind(2, value);
    s.run();
}

juce::var Library::settings() const
{
    auto result = defaultSettings();
    const auto stored = juce::JSON::parse(readValue("settings"));
    if (auto* o = stored.getDynamicObject())
        for (const auto& p : o->getProperties())
            if (result.getDynamicObject()->hasProperty(p.name))
                result.getDynamicObject()->setProperty(p.name, p.value);
    return result;
}

void Library::setSetting(const juce::String& key, const juce::var& value)
{
    const std::lock_guard lock(mutex_);
    auto all = settings();
    if (!all.getDynamicObject()->hasProperty(key)) return;
    all.getDynamicObject()->setProperty(key, value);
    writeValue("settings", juce::JSON::toString(all, true));
}

void Library::resetSettings() { writeValue("settings", juce::JSON::toString(defaultSettings(), true)); }

// ---- folders ---------------------------------------------------------------

std::vector<ScanFolder> Library::folders() const
{
    const std::lock_guard lock(mutex_);
    std::vector<ScanFolder> list;
    Statement s(db_->handle(), "SELECT path, grp FROM folders ORDER BY rowid");
    while (s.row()) list.push_back({ juce::File(s.text(0)), static_cast<int>(s.integer(1)) });
    return list;
}

void Library::addFolder(const juce::File& folder)
{
    if (!folder.exists()) return;
    const std::lock_guard lock(mutex_);
    Statement s(db_->handle(), "INSERT OR IGNORE INTO folders (path, grp) VALUES (?, 0)");
    s.bind(1, folder.getFullPathName());
    s.run();
}

void Library::removeFolder(const juce::File& folder)
{
    const std::lock_guard lock(mutex_);
    Statement s(db_->handle(), "DELETE FROM folders WHERE path = ?");
    s.bind(1, folder.getFullPathName());
    s.run();
}

void Library::clearFolders()
{
    const std::lock_guard lock(mutex_);
    db_->exec("DELETE FROM folders");
}

void Library::setFolderGroup(const juce::File& folder, int group)
{
    const std::lock_guard lock(mutex_);
    Statement s(db_->handle(), "UPDATE folders SET grp = ? WHERE path = ?");
    s.bind(1, static_cast<juce::int64>(group)).bind(2, folder.getFullPathName());
    s.run();
}

// ---- scanning --------------------------------------------------------------

juce::String Library::startScan(bool findDuplicates, std::vector<ScanFolder> only)
{
    if (engine_.progress().state != ScanState::idle) return "A scan is already running";
    if (!cache_.isOpen()) return "The cache folder is unreachable. Reconnect its drive or choose another folder in Preferences.";
    const bool subset = !only.empty();
    ScanRequest request;
    request.folders = subset ? only : folders();
    if (request.folders.empty()) return "Add a folder first";
    for (const auto& f : request.folders)
        if (!f.path.exists()) return "This folder is unreachable: " + f.path.getFullPathName();

    const auto s = settings();
    request.findDuplicates = findDuplicates;
    request.options.tagsOn = s["tagsOn"];
    request.options.tags = static_cast<float>(static_cast<double>(s["tags"]));
    request.options.contentOn = s["contentOn"];
    request.options.content = static_cast<float>(static_cast<double>(s["content"]));
    request.options.depth = s["depth"].toString() == "basic" ? Depth::basic : Depth::advanced;
    request.options.durationOn = s["durationOn"];
    request.options.duration = static_cast<float>(static_cast<double>(s["duration"]));
    request.options.exhaustive = s["exhaustive"];
    if (findDuplicates && !request.options.tagsOn && !request.options.contentOn)
        return "Enable Tags or Content in Preferences";
    request.threads = static_cast<bool>(s["threadsOn"]) ? juce::jmax(1, static_cast<int>(s["threads"])) : 0;
    request.readsPerDrive = static_cast<bool>(s["driveReadsOn"]) ? juce::jmax(1, static_cast<int>(s["driveReads"])) : 0;
    request.worker = locations_.worker;
    request.extensions = locations_.extensions;
    {
        const std::lock_guard lock(mutex_);
        request.ignored = [ignores = ignores_](const Track& a, const Track& b) {
            const auto x = fromUtf8(a.path), y = fromUtf8(b.path);
            return ignores.count({ x, y }) > 0 || ignores.count({ y, x }) > 0;
        };
        scanningDuplicates_ = findDuplicates;
        scanning_.clear();
        failures_.clear();
        if (findDuplicates) pairs_.clear();
        else if (!subset) analysis_.clear();
        ++revision_;
    }
    log(juce::String("Scan started: ") + (findDuplicates ? "duplicates" : "analysis"));
    engine_.start(std::move(request));
    return {};
}

void Library::trackReady(int scanId, std::shared_ptr<const Track> track)
{
    const std::lock_guard lock(mutex_);
    // Ids are stable per path for the life of the session.
    int id = 0;
    for (const auto& [existing, t] : tracks_)
        if (t->path == track->path) { id = existing; break; }
    const bool known = id != 0;
    if (!known) id = tracks_.empty() ? 1 : tracks_.rbegin()->first + 1;
    tracks_[id] = track;
    scanning_[scanId] = track;
    if (scanningDuplicates_) return;
    // A new row is appended to the analysis list and the interface asks for the tail only; the revision
    // changes when a row already shown is replaced, which makes the interface reload the whole list.
    if (!known || std::find(analysis_.begin(), analysis_.end(), id) == analysis_.end()) analysis_.push_back(id);
    else ++revision_;
}

void Library::pairsFound(const std::vector<Pair>& found)
{
    const std::lock_guard lock(mutex_);
    const auto idOf = [this](int scanId) {
        const auto& wanted = scanning_.at(scanId);
        for (const auto& [id, t] : tracks_)
            if (t == wanted) return id;
        return 0;
    };
    for (auto p : found) {
        p.a = idOf(p.a);
        p.b = idOf(p.b);
        if (p.a && p.b) pairs_.push_back(p);
    }
    ++revision_;
    if (juce::Time::currentTimeMillis() - lastSave_ > 5000) saveSession();
}

void Library::fileFailed(const juce::String& path, const juce::String& reason)
{
    {
        const std::lock_guard lock(mutex_);
        failures_.add(path + " — " + reason);
        ++revision_;
    }
    log("Failed: " + path + " — " + reason);
}

void Library::scanFinished(bool completed)
{
    saveSession();
    {
        const std::lock_guard lock(mutex_);
        ++revision_;
    }
    log(completed ? "Scan complete" : "Scan stopped");
}

// ---- results ---------------------------------------------------------------

size_t Library::analysisCount() const { const std::lock_guard lock(mutex_); return analysis_.size(); }
juce::int64 Library::revision() const { const std::lock_guard lock(mutex_); return revision_; }
TrackMap Library::tracks() const { const std::lock_guard lock(mutex_); return tracks_; }
std::vector<Pair> Library::pairs() const { const std::lock_guard lock(mutex_); return pairs_; }
std::vector<int> Library::analysisList(size_t from) const
{
    const std::lock_guard lock(mutex_);
    return from >= analysis_.size() ? std::vector<int>() : std::vector<int>(analysis_.begin() + static_cast<std::ptrdiff_t>(from), analysis_.end());
}
juce::StringArray Library::failures() const { const std::lock_guard lock(mutex_); return failures_; }

std::shared_ptr<const Track> Library::track(int id) const
{
    const std::lock_guard lock(mutex_);
    const auto it = tracks_.find(id);
    return it == tracks_.end() ? nullptr : it->second;
}

void Library::clearResults(bool analysisView)
{
    {
        const std::lock_guard lock(mutex_);
        if (analysisView) analysis_.clear();
        else pairs_.clear();
        ++revision_;
    }
    saveSession();
}

void Library::saveSession()
{
    const std::lock_guard lock(mutex_);
    std::set<int> needed(analysis_.begin(), analysis_.end());
    for (const auto& p : pairs_) { needed.insert(p.a); needed.insert(p.b); }
    const std::set<int> analysed(analysis_.begin(), analysis_.end());
    db_->exec("BEGIN");
    db_->exec("DELETE FROM session_tracks");
    db_->exec("DELETE FROM session_pairs");
    for (const int id : needed) {
        const auto it = tracks_.find(id);
        if (it == tracks_.end()) continue;
        Statement s(db_->handle(), "INSERT INTO session_tracks (id, path, analysis) VALUES (?, ?, ?)");
        s.bind(1, static_cast<juce::int64>(id)).bind(2, fromUtf8(it->second->path)).bind(3, static_cast<juce::int64>(analysed.count(id)));
        s.run();
    }
    for (const auto& p : pairs_) {
        Statement s(db_->handle(), "INSERT INTO session_pairs (a, b, content, tags) VALUES (?, ?, ?, ?)");
        s.bind(1, static_cast<juce::int64>(p.a)).bind(2, static_cast<juce::int64>(p.b))
            .bind(3, static_cast<double>(p.content)).bind(4, static_cast<double>(p.tags));
        s.run();
    }
    db_->exec("COMMIT");
    lastSave_ = juce::Time::currentTimeMillis();
}

void Library::restoreSession()
{
    const std::lock_guard lock(mutex_);
    {
        Statement s(db_->handle(), "SELECT id, path, analysis FROM session_tracks ORDER BY id");
        while (s.row()) {
            auto cached = cache_.get(s.text(1));
            if (!cached || !juce::File(s.text(1)).existsAsFile()) continue;
            const int id = static_cast<int>(s.integer(0));
            tracks_[id] = std::make_shared<const Track>(std::move(*cached));
            if (s.integer(2) != 0) analysis_.push_back(id);
        }
    }
    Statement s(db_->handle(), "SELECT a, b, content, tags FROM session_pairs");
    while (s.row()) {
        const Pair p { static_cast<int>(s.integer(0)), static_cast<int>(s.integer(1)),
                       static_cast<float>(s.real(2)), static_cast<float>(s.real(3)) };
        if (tracks_.count(p.a) && tracks_.count(p.b)) pairs_.push_back(p);
    }
    ++revision_;
}

void Library::forget(const std::set<int>& ids)
{
    std::erase_if(pairs_, [&](const Pair& p) { return ids.count(p.a) || ids.count(p.b); });
    std::erase_if(analysis_, [&](int id) { return ids.count(id) > 0; });
    for (const int id : ids) tracks_.erase(id);
    ++revision_;
}

void Library::relocated(int id, const juce::File& to)
{
    const auto it = tracks_.find(id);
    if (it == tracks_.end()) return;
    auto copy = std::make_shared<Track>(*it->second);
    cache_.remove(fromUtf8(copy->path));
    copy->path = to.getFullPathName().toStdString();
    copy->mtime = to.getLastModificationTime().toMilliseconds();
    copy->size = to.getSize();
    cache_.put(*copy);
    it->second = copy;
    ++revision_;
}

// ---- actions ---------------------------------------------------------------

juce::String Library::trash(const std::vector<int>& ids)
{
    juce::StringArray errors;
    std::set<int> gone;
    {
        const std::lock_guard lock(mutex_);
        for (const int id : ids) {
            const auto it = tracks_.find(id);
            if (it == tracks_.end()) continue;
            const juce::File file(fromUtf8(it->second->path));
            const auto error = fileops::trash(file);
            if (error.isEmpty()) {
                gone.insert(id);
                cache_.remove(file.getFullPathName());
                log("Moved to Trash: " + file.getFullPathName());
            } else {
                errors.add(file.getFileName() + ": " + error);
            }
        }
        forget(gone);
    }
    saveSession();
    return errors.joinIntoString("\n");
}

juce::String Library::move(const std::vector<int>& ids, const juce::File& destination)
{
    juce::StringArray errors;
    std::set<int> gone;
    {
        const std::lock_guard lock(mutex_);
        for (const int id : ids) {
            const auto it = tracks_.find(id);
            if (it == tracks_.end()) continue;
            const juce::File file(fromUtf8(it->second->path));
            juce::File moved;
            const auto error = fileops::move(file, destination, moved);
            if (error.isEmpty()) {
                log("Moved: " + file.getFullPathName() + " -> " + moved.getFullPathName());
                relocated(id, moved);
                gone.insert(id);
            } else {
                errors.add(file.getFileName() + ": " + error);
            }
        }
        // Moved files leave the results.
        std::erase_if(pairs_, [&](const Pair& p) { return gone.count(p.a) || gone.count(p.b); });
        std::erase_if(analysis_, [&](int id) { return gone.count(id) > 0; });
        ++revision_;
    }
    saveSession();
    return errors.joinIntoString("\n");
}

juce::String Library::swap(int a, int b)
{
    const std::lock_guard lock(mutex_);
    const auto x = track(a), y = track(b);
    if (!x || !y) return "File not found";
    const juce::File fileA(fromUtf8(x->path)), fileB(fromUtf8(y->path));
    juce::File newA, newB;
    const auto error = fileops::swap(fileA, fileB, newA, newB);
    if (error.isEmpty()) {
        relocated(a, newA);
        relocated(b, newB);
        cache_.put(*tracks_.at(a));
        log("Swapped: " + fileA.getFullPathName() + " <-> " + fileB.getFullPathName());
        saveSession();
    }
    return error;
}

juce::String Library::editTags(int id, const Tags& tags, const juce::String& newName,
                               const std::function<bool(const juce::File&, const Tags&, juce::String&)>& writer)
{
    const std::lock_guard lock(mutex_);
    const auto t = track(id);
    if (!t) return "File not found";
    juce::File file(fromUtf8(t->path));
    juce::String error;
    if (!writer(file, tags, error)) return error;
    auto updated = std::make_shared<Track>(*t);
    updated->tags = tags;
    updated->size = file.getSize();
    updated->mtime = file.getLastModificationTime().toMilliseconds();
    tracks_[id] = updated;
    cache_.put(*updated);
    log("Tags written: " + file.getFullPathName());
    if (newName.isNotEmpty() && newName != file.getFileName()) {
        juce::File renamed;
        error = fileops::rename(file, newName, renamed);
        if (error.isNotEmpty()) return error;
        log("Renamed: " + file.getFullPathName() + " -> " + renamed.getFullPathName());
        relocated(id, renamed);
    }
    ++revision_;
    saveSession();
    return {};
}

void Library::ignore(const std::vector<int>& ids)
{
    {
        const std::lock_guard lock(mutex_);
        const std::set<int> chosen(ids.begin(), ids.end());
        for (const auto& p : pairs_) {
            if (!chosen.count(p.a) && !chosen.count(p.b)) continue;
            const auto a = fromUtf8(tracks_.at(p.a)->path), b = fromUtf8(tracks_.at(p.b)->path);
            ignores_.insert({ a, b });
            Statement s(db_->handle(), "INSERT OR IGNORE INTO ignores (a, b) VALUES (?, ?)");
            s.bind(1, a).bind(2, b);
            s.run();
        }
        std::erase_if(pairs_, [&](const Pair& p) { return chosen.count(p.a) || chosen.count(p.b); });
        std::erase_if(analysis_, [&](int id) { return chosen.count(id) > 0; });
        ++revision_;
    }
    saveSession();
}

int Library::ignoredCount() const { const std::lock_guard lock(mutex_); return static_cast<int>(ignores_.size()); }

void Library::clearIgnores()
{
    const std::lock_guard lock(mutex_);
    ignores_.clear();
    db_->exec("DELETE FROM ignores");
}

// ---- cache -----------------------------------------------------------------

juce::File Library::configuredCacheFolder() const
{
    const auto stored = readValue("cacheFolder");
    return stored.isEmpty() ? locations_.defaultCache : juce::File(stored);
}

juce::File Library::cacheFolder() const { return cache_.isOpen() ? cache_.folder() : configuredCacheFolder(); }

juce::String Library::retryCache()
{
    const auto folder = configuredCacheFolder();
    // A chosen folder that vanished is reported, never silently recreated.
    if (folder != locations_.defaultCache && !folder.getChildFile(Cache::fileName).existsAsFile()) {
        cache_.close();
        return "The cache folder is unreachable: " + folder.getFullPathName();
    }
    return cache_.open(folder) ? juce::String() : "The cache could not be opened in " + folder.getFullPathName();
}

void Library::clearCache()
{
    if (engine_.progress().state == ScanState::idle) cache_.clear();
}

int Library::compressCache()
{
    return engine_.progress().state == ScanState::idle ? cache_.compress() : -1;
}

juce::String Library::moveCache(const juce::File& destination, ExistingCache existing)
{
    if (engine_.progress().state != ScanState::idle) return "Stop the scan before moving the cache";
    if (!destination.isDirectory() && destination.createDirectory().failed()) return "Cannot create that folder";
    const bool open = cache_.isOpen();
    const auto source = open ? cache_.folder() : juce::File();
    if (open && source == destination) return "The cache is already there";
    const auto target = destination.getChildFile(Cache::fileName);
    const auto remember = [this](const juce::File& folder) {
        writeValue("cacheFolder", folder == locations_.defaultCache ? juce::String() : folder.getFullPathName());
    };

    if (target.existsAsFile() && existing == ExistingCache::ask) return "exists";
    if (target.existsAsFile() && existing == ExistingCache::use) {
        if (!cache_.open(destination)) {
            if (open) cache_.open(source);
            return "The cache in that folder could not be opened";
        }
        remember(destination);
        return {};
    }
    if (!open) {   // nothing to move: the old folder is unreachable
        if (!cache_.open(destination)) return "The cache could not be created there";
        remember(destination);
        return {};
    }

    // Copy, verify, switch, then remove the old file. Any failure keeps the old cache in use.
    cache_.close();
    const auto from = source.getChildFile(Cache::fileName);
    const auto part = destination.getChildFile(juce::String(Cache::fileName) + ".part");
    const auto fail = [&](const juce::String& reason) {
        part.deleteFile();
        cache_.open(source);
        return reason;
    };
    part.deleteFile();
    if (!from.copyFileTo(part)) return fail("The cache could not be copied (is the drive full?)");
    if (!from.hasIdenticalContentTo(part)) return fail("The copy did not verify");
    if (!part.moveFileTo(target)) return fail("The cache could not be put in place");
    if (!cache_.open(destination)) return fail("The moved cache could not be opened");
    remember(destination);
    from.deleteFile();
    log("Cache moved: " + source.getFullPathName() + " -> " + destination.getFullPathName());
    return {};
}

// ---- export, save, open ----------------------------------------------------

juce::String Library::exportResults(const juce::File& file) const
{
    const auto all = tracks();
    const auto groups = buildGroups(all, pairs());
    const auto extension = file.getFileExtension().toLowerCase();
    juce::String out;
    const auto percent = [](float v) { return v < 0 ? juce::String() : juce::String(juce::roundToInt(v)); };
    const juce::StringArray header { "Group", "File", "Folder", "% content", "% tags", "Duration (s)", "Size (bytes)", "Bitrate", "Format" };

    const auto forEachRow = [&](const std::function<void(const juce::StringArray&, const Track&)>& row) {
        int number = 1;
        for (const auto& g : groups) {
            const auto emit = [&](int id, float content, float tags) {
                const Track& t = *all.at(id);
                const juce::File f(fromUtf8(t.path));
                row({ juce::String(number), f.getFileName(), f.getParentDirectory().getFullPathName(), percent(content), percent(tags),
                      juce::String(juce::roundToInt(t.info.duration)), juce::String(t.size), juce::String(t.info.bitrate),
                      fromUtf8(t.info.format) }, t);
            };
            emit(g.base, -1, -1);
            for (const auto& m : g.members) emit(m.id, m.content, m.tags);
            ++number;
        }
    };

    if (extension == ".csv") {
        juce::StringArray cells;
        for (const auto& h : header) cells.add(csv(h));
        out << cells.joinIntoString(",") << "\r\n";
        forEachRow([&](const juce::StringArray& r, const Track&) {
            juce::StringArray quoted;
            for (const auto& v : r) quoted.add(csv(v));
            out << quoted.joinIntoString(",") << "\r\n";
        });
    } else if (extension == ".html") {
        out << "<!doctype html>\n<meta charset=\"utf-8\">\n<title>Duplicity results</title>\n"
               "<style>td,th{padding:4px 10px;text-align:left}th{background:#ccc}</style>\n<table>\n<tr>";
        for (const auto& h : header) out << "<th>" << html(h) << "</th>";
        out << "</tr>\n";
        forEachRow([&](const juce::StringArray& r, const Track&) {
            out << "<tr>";
            for (const auto& v : r) out << "<td>" << html(v) << "</td>";
            out << "</tr>\n";
        });
        out << "</table>\n";
    } else if (extension == ".m3u" || extension == ".m3u8") {
        out << "#EXTM3U\n";
        forEachRow([&](const juce::StringArray& r, const Track& t) {
            out << "#EXTINF:" << juce::roundToInt(t.info.duration) << "," << r[1] << "\n" << fromUtf8(t.path) << "\n";
        });
    } else {
        return "Unknown export format";
    }
    return file.replaceWithText(out, false, false, "\n") ? juce::String() : "The file could not be written";
}

juce::String Library::saveResults(const juce::File& file, const std::vector<int>& marked) const
{
    const std::lock_guard lock(mutex_);
    const juce::TemporaryFile temporary(file);
    {
        Database out(temporary.getFile());
        if (!out.isOpen()) return "The file could not be written";
        out.exec("PRAGMA user_version = 1");
        out.exec("CREATE TABLE tracks (id INTEGER PRIMARY KEY, data BLOB, marked INTEGER, analysis INTEGER)");
        out.exec("CREATE TABLE pairs (a INTEGER, b INTEGER, content REAL, tags REAL)");
        out.exec("BEGIN");
        const std::set<int> marks(marked.begin(), marked.end()), analysed(analysis_.begin(), analysis_.end());
        for (const auto& [id, t] : tracks_) {
            const auto bytes = serialize(*t);
            Statement s(out.handle(), "INSERT INTO tracks VALUES (?, ?, ?, ?)");
            s.bind(1, static_cast<juce::int64>(id)).bind(2, bytes.data(), bytes.size())
                .bind(3, static_cast<juce::int64>(marks.count(id))).bind(4, static_cast<juce::int64>(analysed.count(id)));
            if (!s.run()) return "The file could not be written";
        }
        for (const auto& p : pairs_) {
            Statement s(out.handle(), "INSERT INTO pairs VALUES (?, ?, ?, ?)");
            s.bind(1, static_cast<juce::int64>(p.a)).bind(2, static_cast<juce::int64>(p.b))
                .bind(3, static_cast<double>(p.content)).bind(4, static_cast<double>(p.tags));
            if (!s.run()) return "The file could not be written";
        }
        if (!out.exec("COMMIT")) return "The file could not be written";
    }
    return temporary.overwriteTargetFileWithTemporary() ? juce::String() : "The file could not be written";
}

juce::String Library::openResults(const juce::File& file, std::vector<int>& marked)
{
    if (engine_.progress().state != ScanState::idle) return "Stop the scan first";
    if (!file.existsAsFile()) return "File not found";
    Database in(file);
    Statement version(in.handle(), "PRAGMA user_version");
    if (!version.row() || version.integer(0) != 1) return "This is not a Duplicity results file";
    TrackMap loaded;
    std::vector<int> analysed;
    {
        Statement s(in.handle(), "SELECT id, data, marked, analysis FROM tracks");
        while (s.row()) {
            size_t size = 0;
            const void* data = s.blob(1, size);
            auto t = deserialize(data, size);
            if (!t) continue;
            const int id = static_cast<int>(s.integer(0));
            loaded[id] = std::make_shared<const Track>(std::move(*t));
            if (s.integer(2) != 0) marked.push_back(id);
            if (s.integer(3) != 0) analysed.push_back(id);
        }
    }
    std::vector<Pair> loadedPairs;
    Statement s(in.handle(), "SELECT a, b, content, tags FROM pairs");
    while (s.row()) {
        const Pair p { static_cast<int>(s.integer(0)), static_cast<int>(s.integer(1)),
                       static_cast<float>(s.real(2)), static_cast<float>(s.real(3)) };
        if (loaded.count(p.a) && loaded.count(p.b)) loadedPairs.push_back(p);
    }
    {
        const std::lock_guard lock(mutex_);
        tracks_ = std::move(loaded);
        pairs_ = std::move(loadedPairs);
        analysis_ = std::move(analysed);
        ++revision_;
    }
    saveSession();
    return {};
}

void Library::log(const juce::String& line) const
{
    const auto now = juce::Time::getCurrentTime();
    const auto file = locations_.data.getChildFile("logs").getChildFile(now.formatted("%Y-%m-%d") + ".log");
    file.getParentDirectory().createDirectory();
    file.appendText(now.formatted("%H:%M:%S ") + line + "\n", false, false, "\n");
}

} // namespace duplicity
