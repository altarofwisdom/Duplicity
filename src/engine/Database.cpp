#include "engine/Database.h"
#include "core/Serialize.h"
#include <cstring>
#include <sqlite3.h>

namespace duplicity {

/* Stored form: version word, length of the serialized track, then the track deflated. */
std::vector<std::uint8_t> compressEntry(const void* serialized, size_t size)
{
    juce::MemoryBlock packed;
    {
        juce::MemoryOutputStream sink(packed, false);
        juce::GZIPCompressorOutputStream deflate(sink, 6);
        deflate.write(serialized, size);
        deflate.flush();
    }
    std::vector<std::uint8_t> out(sizeof(std::uint32_t) + sizeof(std::uint64_t) + packed.getSize());
    const std::uint32_t version = kStoredVersion;
    const std::uint64_t length = size;
    std::memcpy(out.data(), &version, sizeof(version));
    std::memcpy(out.data() + sizeof(version), &length, sizeof(length));
    std::memcpy(out.data() + sizeof(version) + sizeof(length), packed.getData(), packed.getSize());
    return out;
}

bool isCompressedEntry(const void* entry, size_t size)
{
    std::uint32_t version = 0;
    if (size < sizeof(version)) return false;
    std::memcpy(&version, entry, sizeof(version));
    return version == kStoredVersion;
}

std::optional<Track> readEntry(const void* entry, size_t size)
{
    if (!isCompressedEntry(entry, size)) return deserialize(entry, size);
    constexpr size_t header = sizeof(std::uint32_t) + sizeof(std::uint64_t);
    std::uint64_t length = 0;
    if (size < header) return std::nullopt;
    std::memcpy(&length, static_cast<const std::uint8_t*>(entry) + sizeof(std::uint32_t), sizeof(length));
    if (length > (std::uint64_t(1) << 30)) return std::nullopt;
    juce::MemoryInputStream packed(static_cast<const std::uint8_t*>(entry) + header, size - header, false);
    juce::GZIPDecompressorInputStream inflate(&packed, false);
    std::vector<std::uint8_t> body(static_cast<size_t>(length));
    if (inflate.read(body.data(), static_cast<int>(length)) != static_cast<int>(length)) return std::nullopt;
    return deserialize(body.data(), body.size());
}

Statement::Statement(sqlite3* db, const char* sql)
{
    if (db != nullptr) sqlite3_prepare_v2(db, sql, -1, &statement_, nullptr);
}
Statement::~Statement() { sqlite3_finalize(statement_); }

Statement& Statement::bind(int i, const juce::String& v)
{
    sqlite3_bind_text(statement_, i, v.toRawUTF8(), -1, SQLITE_TRANSIENT);
    return *this;
}
Statement& Statement::bind(int i, juce::int64 v) { sqlite3_bind_int64(statement_, i, v); return *this; }
Statement& Statement::bind(int i, double v) { sqlite3_bind_double(statement_, i, v); return *this; }
Statement& Statement::bind(int i, const void* data, size_t size)
{
    sqlite3_bind_blob64(statement_, i, data, size, SQLITE_TRANSIENT);
    return *this;
}
bool Statement::row() { return statement_ != nullptr && sqlite3_step(statement_) == SQLITE_ROW; }
bool Statement::run() { return statement_ != nullptr && sqlite3_step(statement_) == SQLITE_DONE; }
juce::String Statement::text(int c) const
{
    const auto* p = sqlite3_column_text(statement_, c);
    return p != nullptr ? juce::String::fromUTF8(reinterpret_cast<const char*>(p)) : juce::String();
}
juce::int64 Statement::integer(int c) const { return sqlite3_column_int64(statement_, c); }
double Statement::real(int c) const { return sqlite3_column_double(statement_, c); }
const void* Statement::blob(int c, size_t& size) const
{
    const void* p = sqlite3_column_blob(statement_, c);
    size = static_cast<size_t>(sqlite3_column_bytes(statement_, c));
    return p;
}

Database::Database(const juce::File& file) : file_(file)
{
    file.getParentDirectory().createDirectory();
    if (sqlite3_open(file.getFullPathName().toRawUTF8(), &db_) != SQLITE_OK) {
        sqlite3_close(db_);
        db_ = nullptr;
        return;
    }
    sqlite3_busy_timeout(db_, 5000);
}
Database::~Database() { sqlite3_close(db_); }
bool Database::exec(const char* sql) { return db_ != nullptr && sqlite3_exec(db_, sql, nullptr, nullptr, nullptr) == SQLITE_OK; }

bool Cache::open(const juce::File& folder)
{
    const std::lock_guard lock(mutex_);
    db_ = std::make_unique<Database>(folder.getChildFile(fileName));
    if (!db_->isOpen()
        || !db_->exec("CREATE TABLE IF NOT EXISTS files (path TEXT PRIMARY KEY, size INTEGER, mtime INTEGER, data BLOB)")) {
        db_.reset();
        return false;
    }
    return true;
}

void Cache::close()
{
    const std::lock_guard lock(mutex_);
    db_.reset();
}

bool Cache::isOpen() const
{
    const std::lock_guard lock(mutex_);
    return db_ != nullptr;
}

juce::File Cache::folder() const
{
    const std::lock_guard lock(mutex_);
    return db_ != nullptr ? db_->file().getParentDirectory() : juce::File();
}

std::optional<Track> Cache::get(const juce::String& path, juce::int64 size, juce::int64 mtime)
{
    auto t = get(path);
    if (t && t->size == size && t->mtime == mtime) return t;
    return std::nullopt;
}

std::optional<Track> Cache::get(const juce::String& path)
{
    const std::lock_guard lock(mutex_);
    if (db_ == nullptr) return std::nullopt;
    Statement s(db_->handle(), "SELECT data FROM files WHERE path = ?");
    s.bind(1, path);
    if (!s.row()) return std::nullopt;
    size_t size = 0;
    const void* data = s.blob(0, size);
    return readEntry(data, size);
}

void Cache::put(const Track& track)
{
    const auto serialized = serialize(track);
    const auto bytes = compressEntry(serialized.data(), serialized.size());
    const std::lock_guard lock(mutex_);
    if (db_ == nullptr) return;
    Statement s(db_->handle(), "INSERT OR REPLACE INTO files (path, size, mtime, data) VALUES (?, ?, ?, ?)");
    s.bind(1, juce::String::fromUTF8(track.path.c_str()))
        .bind(2, static_cast<juce::int64>(track.size))
        .bind(3, static_cast<juce::int64>(track.mtime))
        .bind(4, bytes.data(), bytes.size());
    s.run();
}

void Cache::remove(const juce::String& path)
{
    const std::lock_guard lock(mutex_);
    if (db_ == nullptr) return;
    Statement s(db_->handle(), "DELETE FROM files WHERE path = ?");
    s.bind(1, path);
    s.run();
}

void Cache::clear()
{
    const std::lock_guard lock(mutex_);
    if (db_ == nullptr) return;
    db_->exec("DELETE FROM files");
    db_->exec("VACUUM");
}

int Cache::compress()
{
    std::vector<juce::int64> old;
    {
        const std::lock_guard lock(mutex_);
        if (db_ == nullptr) return -1;
        Statement s(db_->handle(), "SELECT rowid FROM files WHERE hex(substr(data, 1, 1)) <> '04'");
        while (s.row()) old.push_back(s.integer(0));
    }
    int rewritten = 0;
    for (const auto rowid : old) {
        const std::lock_guard lock(mutex_);
        if (db_ == nullptr) return -1;
        std::vector<std::uint8_t> packed;
        {
            Statement s(db_->handle(), "SELECT data FROM files WHERE rowid = ?");
            s.bind(1, rowid);
            if (!s.row()) continue;
            size_t size = 0;
            const void* data = s.blob(0, size);
            if (isCompressedEntry(data, size)) continue;
            packed = compressEntry(data, size);
        }
        Statement update(db_->handle(), "UPDATE files SET data = ? WHERE rowid = ?");
        update.bind(1, packed.data(), packed.size()).bind(2, rowid);
        if (update.run()) ++rewritten;
    }
    const std::lock_guard lock(mutex_);
    if (db_ != nullptr) db_->exec("VACUUM");
    return rewritten;
}

juce::int64 Cache::sizeOnDisk() const
{
    const std::lock_guard lock(mutex_);
    return db_ != nullptr ? db_->file().getSize() : 0;
}

} // namespace duplicity
