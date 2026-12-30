#pragma once
#include "core/Types.h"
#include <juce_core/juce_core.h>
#include <memory>
#include <mutex>
#include <optional>

struct sqlite3;
struct sqlite3_stmt;

namespace duplicity {

class Statement {
public:
    Statement(sqlite3* db, const char* sql);
    ~Statement();
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    Statement& bind(int index, const juce::String& value);
    Statement& bind(int index, juce::int64 value);
    Statement& bind(int index, double value);
    Statement& bind(int index, const void* data, size_t size);
    bool row();              // true while a row is available
    bool run();              // true on success
    juce::String text(int column) const;
    juce::int64 integer(int column) const;
    double real(int column) const;
    const void* blob(int column, size_t& size) const;

private:
    sqlite3_stmt* statement_ = nullptr;
};

class Database {
public:
    explicit Database(const juce::File& file);
    ~Database();
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    bool isOpen() const { return db_ != nullptr; }
    bool exec(const char* sql);
    sqlite3* handle() const { return db_; }
    const juce::File& file() const { return file_; }

private:
    juce::File file_;
    sqlite3* db_ = nullptr;
};

/* cache.db: features of every file already decoded (REQ-AUD-008). Thread safe. */
/* A cache entry as stored: the serialized track, deflated. Entries written before compression existed
   are the serialized track itself and are still read. */
constexpr std::uint32_t kStoredVersion = 4;
std::vector<std::uint8_t> compressEntry(const void* serialized, size_t size);
bool isCompressedEntry(const void* entry, size_t size);
std::optional<Track> readEntry(const void* entry, size_t size);

class Cache {
public:
    static constexpr const char* fileName = "cache.db";

    bool open(const juce::File& folder);
    void close();
    bool isOpen() const;
    juce::File folder() const;

    std::optional<Track> get(const juce::String& path, juce::int64 size, juce::int64 mtime);
    std::optional<Track> get(const juce::String& path);
    void put(const Track& track);
    void remove(const juce::String& path);
    void clear();
    /* Stores every entry written before compression existed in its compressed form, then gives the space back
       to the disk. Returns how many entries were rewritten, or -1 when the cache is not open. */
    int compress();
    juce::int64 sizeOnDisk() const;

private:
    mutable std::mutex mutex_;
    std::unique_ptr<Database> db_;
};

} // namespace duplicity
