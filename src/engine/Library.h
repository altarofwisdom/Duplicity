#pragma once
#include "core/Grouping.h"
#include "engine/ScanEngine.h"
#include <set>

namespace duplicity {

/* The application's state: folders, settings, results and the actions on them.
   Public methods are called from the message thread; scan callbacks arrive on the scan thread. */
class Library : private ScanListener {
public:
    struct Locations {
        juce::File data;          // duplicity.db, logs
        juce::File defaultCache;
        juce::File worker;
        juce::StringArray extensions;
    };

    explicit Library(Locations locations);
    ~Library() override;

    // ---- settings
    juce::var settings() const;
    void setSetting(const juce::String& key, const juce::var& value);
    void resetSettings();

    // ---- folders
    std::vector<ScanFolder> folders() const;
    void addFolder(const juce::File& folder);
    void removeFolder(const juce::File& folder);
    void clearFolders();
    void setFolderGroup(const juce::File& folder, int group);

    // ---- scanning
    juce::String startScan(bool findDuplicates, std::vector<ScanFolder> only = {});
    void note(const juce::String& line) const { log(line); }
    void pauseScan(bool paused) { engine_.setPaused(paused); }
    void stopScan() { engine_.stop(); }
    void waitForScan() { engine_.wait(); }
    ScanProgress progress() const { return engine_.progress(); }

    // ---- results
    juce::int64 revision() const;
    size_t analysisCount() const;
    TrackMap tracks() const;
    std::vector<Pair> pairs() const;
    std::vector<int> analysisList(size_t from = 0) const;   // the ids from this position on
    std::shared_ptr<const Track> track(int id) const;
    juce::StringArray failures() const;
    void clearResults(bool analysisView);

    // ---- actions; each returns an empty string on success
    juce::String trash(const std::vector<int>& ids);
    juce::String move(const std::vector<int>& ids, const juce::File& destination);
    juce::String swap(int a, int b);
    juce::String editTags(int id, const Tags& tags, const juce::String& newName,
                          const std::function<bool(const juce::File&, const Tags&, juce::String&)>& writer);
    void ignore(const std::vector<int>& ids);
    int ignoredCount() const;
    void clearIgnores();

    // ---- cache location (REQ-AUD-010)
    juce::File cacheFolder() const;
    bool cacheAvailable() const { return cache_.isOpen(); }
    juce::int64 cacheSize() const { return cache_.sizeOnDisk(); }
    void clearCache();
    /* Compresses the entries stored before compression existed. Returns the number rewritten, or -1 while a scan runs. */
    int compressCache();
    enum class ExistingCache { ask, use, replace };
    /* Returns "exists" when the destination already has a cache and `existing` is ask. */
    juce::String moveCache(const juce::File& destination, ExistingCache existing);
    juce::String retryCache();

    // ---- files
    juce::String exportResults(const juce::File& file) const;    // .csv, .html or .m3u
    juce::String saveResults(const juce::File& file, const std::vector<int>& marked) const;
    juce::String openResults(const juce::File& file, std::vector<int>& marked);

private:
    void trackReady(int id, std::shared_ptr<const Track> track) override;
    void pairsFound(const std::vector<Pair>& pairs) override;
    void fileFailed(const juce::String& path, const juce::String& reason) override;
    void scanFinished(bool completed) override;

    juce::String readValue(const juce::String& key) const;
    void writeValue(const juce::String& key, const juce::String& value);
    void saveSession();
    void restoreSession();
    void forget(const std::set<int>& ids);
    void relocated(int id, const juce::File& to);
    void log(const juce::String& line) const;
    juce::File configuredCacheFolder() const;

    Locations locations_;
    std::unique_ptr<Database> db_;
    Cache cache_;

    mutable std::recursive_mutex mutex_;
    TrackMap tracks_;
    std::vector<Pair> pairs_;
    std::vector<int> analysis_;
    juce::StringArray failures_;
    std::set<std::pair<juce::String, juce::String>> ignores_;
    std::map<int, std::shared_ptr<const Track>> scanning_;
    bool scanningDuplicates_ = true;
    juce::int64 revision_ = 0;
    juce::int64 lastSave_ = 0;

    ScanEngine engine_;          // last member: destroyed first, so callbacks never outlive the state
};

} // namespace duplicity
