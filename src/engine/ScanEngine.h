#pragma once
#include "core/Matcher.h"
#include "engine/Database.h"
#include <atomic>
#include <functional>
#include <thread>

namespace duplicity {

struct ScanFolder { juce::File path; int group = 0; };

struct ScanRequest {
    std::vector<ScanFolder> folders;     // a folder or a single file
    bool findDuplicates = true;
    MatchOptions options;
    int threads = 0;                     // 0 = one per core
    int readsPerDrive = 0;               // simultaneous file reads on one drive; 0 = no limit
    juce::File worker;
    juce::StringArray extensions;
    std::function<bool(const Track&, const Track&)> ignored;
};

struct ScanListener {
    virtual ~ScanListener() = default;
    virtual void trackReady(int id, std::shared_ptr<const Track> track) = 0;
    virtual void pairsFound(const std::vector<Pair>& pairs) = 0;
    virtual void fileFailed(const juce::String& path, const juce::String& reason) = 0;
    virtual void scanFinished(bool completed) = 0;
};

enum class ScanState { idle, running, paused };

struct ScanProgress {
    ScanState state = ScanState::idle;
    int done = 0, total = 0, failed = 0, decoded = 0;
    double secondsLeft = -1;
};

/* DES-ARCH-002: enumerates, decodes in worker processes, matches as results arrive. */
class ScanEngine {
public:
    ScanEngine(Cache& cache, ScanListener& listener) : cache_(cache), listener_(listener) {}
    ~ScanEngine() { stop(); }

    bool start(ScanRequest request);
    void setPaused(bool paused);
    void stop();                          // blocks until all workers have ended
    void wait();                          // blocks until the scan ends by itself
    ScanProgress progress() const;

private:
    void run(ScanRequest request);
    std::optional<Track> decode(const juce::File& worker, const juce::File& file, juce::String& error);
    float verify(const juce::File& worker, const Track& a, const Track& b, int offsetFrames);

    Cache& cache_;
    ScanListener& listener_;
    std::thread thread_;
    std::atomic<bool> running_ { false }, paused_ { false }, cancel_ { false };
    std::atomic<int> done_ { 0 }, total_ { 0 }, failed_ { 0 }, decoded_ { 0 };
    std::atomic<juce::int64> startedMs_ { 0 }, pausedMs_ { 0 }, pauseStart_ { 0 };
};

} // namespace duplicity
