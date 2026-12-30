#include "engine/ScanEngine.h"
#include "core/Serialize.h"
#include "decode/Extract.h"
#include <condition_variable>
#include <deque>
#include <map>
#include <utility>

namespace duplicity {
namespace {

/* Caps the files read at the same time on one drive (REQ-PREF-005). A limit of 0 lets everything through. */
class DriveGate {
public:
    DriveGate(int limit, const std::atomic<bool>& cancel) : limit_(limit), cancel_(cancel) {}

    class Slot {
    public:
        Slot(DriveGate* gate, int key) : gate_(gate), key_(key) {}
        Slot(Slot&& other) noexcept : gate_(std::exchange(other.gate_, nullptr)), key_(other.key_) {}
        Slot(const Slot&) = delete;
        Slot& operator=(const Slot&) = delete;
        ~Slot() { if (gate_ != nullptr) gate_->leave(key_); }
    private:
        DriveGate* gate_;
        int key_;
    };

    Slot enter(const juce::File& file)
    {
        if (limit_ <= 0) return { nullptr, 0 };
        const int key = file.getVolumeSerialNumber();
        std::unique_lock lock(mutex_);
        while (busy_[key] >= limit_ && !cancel_) free_.wait_for(lock, std::chrono::milliseconds(100));
        ++busy_[key];
        return { this, key };
    }

private:
    void leave(int key)
    {
        {
            const std::lock_guard lock(mutex_);
            --busy_[key];
        }
        free_.notify_all();
    }

    const int limit_;
    const std::atomic<bool>& cancel_;
    std::mutex mutex_;
    std::condition_variable free_;
    std::map<int, int> busy_;
};

} // namespace

bool ScanEngine::start(ScanRequest request)
{
    if (running_) return false;
    if (thread_.joinable()) thread_.join();
    running_ = true;
    paused_ = false;
    cancel_ = false;
    done_ = total_ = failed_ = decoded_ = 0;
    startedMs_ = juce::Time::currentTimeMillis();
    pausedMs_ = 0;
    thread_ = std::thread([this, r = std::move(request)]() mutable { run(std::move(r)); });
    return true;
}

void ScanEngine::setPaused(bool paused)
{
    if (!running_ || paused == paused_) return;
    if (paused) pauseStart_ = juce::Time::currentTimeMillis();
    else pausedMs_ += juce::Time::currentTimeMillis() - pauseStart_;
    paused_ = paused;
}

void ScanEngine::stop()
{
    cancel_ = true;
    paused_ = false;
    wait();
}

void ScanEngine::wait()
{
    if (thread_.joinable()) thread_.join();
}

ScanProgress ScanEngine::progress() const
{
    ScanProgress p;
    p.state = !running_ ? ScanState::idle : paused_ ? ScanState::paused : ScanState::running;
    p.done = done_;
    p.total = total_;
    p.failed = failed_;
    p.decoded = decoded_;
    if (p.state == ScanState::running && p.done > 0 && p.total > p.done) {
        const double elapsed = static_cast<double>(juce::Time::currentTimeMillis() - startedMs_ - pausedMs_) / 1000.0;
        p.secondsLeft = elapsed / p.done * (p.total - p.done);
    }
    return p;
}

std::optional<Track> ScanEngine::decode(const juce::File& worker, const juce::File& file, juce::String& error)
{
    const juce::TemporaryFile output(".track");
    juce::ChildProcess process;
    if (!process.start(juce::StringArray { worker.getFullPathName(), file.getFullPathName(), output.getFile().getFullPathName() }, 0)) {
        error = "The decoder could not be started";
        return std::nullopt;
    }
    // A worker that takes this long is stuck: 2 minutes, plus 1 s per MB for very large files.
    const auto limit = juce::Time::getMillisecondCounter() + 120000u + static_cast<juce::uint32>(file.getSize() / 1000);
    while (!process.waitForProcessToFinish(100)) {
        if (cancel_) { process.kill(); error = "Cancelled"; return std::nullopt; }
        if (juce::Time::getMillisecondCounter() > limit) {
            process.kill();
            error = "The decoder hung and was stopped";
            return std::nullopt;
        }
    }
    const auto code = process.getExitCode();
    if (code == 0) {
        juce::MemoryBlock data;
        if (output.getFile().loadFileAsData(data))
            if (auto t = deserialize(data.getData(), data.getSize()))
                return t;
    }
    error = code == 2 ? output.getFile().loadFileAsString() : "The decoder crashed";
    return std::nullopt;
}

float ScanEngine::verify(const juce::File& worker, const Track& a, const Track& b, int offsetFrames)
{
    const juce::TemporaryFile output(".verify");
    juce::ChildProcess process;
    if (!process.start(juce::StringArray { worker.getFullPathName(), "--verify", juce::String::fromUTF8(a.path.c_str()),
                                           juce::String::fromUTF8(b.path.c_str()), juce::String(offsetFrames),
                                           output.getFile().getFullPathName() }, 0))
        return -1.0f;
    const auto limit = juce::Time::getMillisecondCounter() + 180000u;
    while (!process.waitForProcessToFinish(50)) {
        if (cancel_ || juce::Time::getMillisecondCounter() > limit) {
            process.kill();
            return -1.0f;
        }
    }
    return process.getExitCode() == 0 ? output.getFile().loadFileAsString().getFloatValue() : -1.0f;
}

void ScanEngine::run(ScanRequest request)
{
    // Enumerate, remembering the group of each file; a file listed twice is scanned once.
    std::map<juce::String, int> files;
    juce::String pattern;
    for (const auto& e : request.extensions) pattern << (pattern.isEmpty() ? "*." : ";*.") << e;
    for (const auto& folder : request.folders) {
        if (cancel_) break;
        if (folder.path.existsAsFile()) {
            files[folder.path.getFullPathName()] = folder.group;
            continue;
        }
        for (const auto& entry : juce::RangedDirectoryIterator(folder.path, true, pattern, juce::File::findFiles)) {
            if (cancel_) break;
            const auto f = entry.getFile();
            // macOS resource forks ("._name") are not audio.
            if (!f.getFileName().startsWith("._") && request.extensions.contains(f.getFileExtension().substring(1), true))
                files[f.getFullPathName()] = folder.group;
        }
    }
    const std::vector<std::pair<juce::String, int>> list(files.begin(), files.end());
    total_ = static_cast<int>(list.size());

    struct Item { int index; std::optional<Track> track; juce::String error; };
    std::mutex mutex;
    std::condition_variable ready;
    std::deque<Item> queue;
    std::atomic<int> next { 0 };
    DriveGate gate(request.readsPerDrive, cancel_);
    juce::String lostFolder;   // first scanned folder found unreachable; guarded by `mutex`

    const int count = request.threads > 0 ? request.threads
                                          : juce::jmax(1, juce::SystemStats::getNumCpus() - 1);
    std::atomic<int> active { count };
    std::vector<std::thread> workers;
    for (int w = 0; w < count; ++w)
        workers.emplace_back([&] {
            for (;;) {
                while (paused_ && !cancel_) juce::Thread::sleep(50);
                if (cancel_) break;
                const int i = next++;
                if (i >= static_cast<int>(list.size())) break;
                const juce::File file(list[static_cast<size_t>(i)].first);
                Item item { i, cache_.get(file.getFullPathName(), file.getSize(), file.getLastModificationTime().toMilliseconds()), {} };
                if (item.track && !item.track->tags.current) {
                    // Cache entry from before BPM, rating, key and energy existed: read the tags again, the audio is not decoded.
                    item.track->tags = readTags(file);
                    cache_.put(*item.track);
                }
                if (!item.track) {
                    const auto slot = gate.enter(file);
                    if (!cancel_) item.track = decode(request.worker, file, item.error);
                    if (item.track) {
                        ++decoded_;
                        cache_.put(*item.track);
                    } else if (!cancel_) {   // a scanned folder that vanished (ejected drive) ends the scan
                        for (const auto& folder : request.folders)
                            if (!folder.path.exists()) {
                                const std::lock_guard lock(mutex);
                                if (lostFolder.isEmpty()) lostFolder = folder.path.getFullPathName();
                                cancel_ = true;
                                break;
                            }
                    }
                }
                {
                    const std::lock_guard lock(mutex);
                    queue.push_back(std::move(item));
                }
                ready.notify_one();
            }
            --active;
            ready.notify_one();
        });

    request.options.verify = [this, worker = request.worker](const Track& a, const Track& b, int offset) {
        return verify(worker, a, b, offset);
    };
    Matcher matcher(request.options);
    std::map<int, int> groups;   // track id -> folder group
    for (;;) {
        Item item { -1, std::nullopt, {} };
        {
            std::unique_lock lock(mutex);
            ready.wait_for(lock, std::chrono::milliseconds(100), [&] { return !queue.empty() || active == 0; });
            if (queue.empty()) {
                if (active == 0) break;
                continue;
            }
            item = std::move(queue.front());
            queue.pop_front();
        }
        if (cancel_) continue;
        const auto& [path, group] = list[static_cast<size_t>(item.index)];
        if (!item.track) {
            ++failed_;
            ++done_;
            listener_.fileFailed(path, item.error);
            continue;
        }
        const int id = item.index + 1;
        groups[id] = group;
        const auto track = std::make_shared<const Track>(std::move(*item.track));
        listener_.trackReady(id, track);
        if (request.findDuplicates) {
            std::map<std::string, int> groupOfPath;
            // Files of the same numbered group are never compared (REQ-LIB-012).
            const auto allowed = [&, group = group](const Track& other) {
                if (group != 0) {
                    const auto it = files.find(juce::String::fromUTF8(other.path.c_str()));
                    if (it != files.end() && it->second == group) return false;
                }
                return !request.ignored || !request.ignored(*track, other);
            };
            const auto pairs = matcher.add(id, track, allowed);
            if (!pairs.empty()) listener_.pairsFound(pairs);
        }
        ++done_;
    }
    for (auto& t : workers) t.join();
    if (lostFolder.isNotEmpty())
        listener_.fileFailed(lostFolder, "The folder is no longer reachable. The scan was stopped.");
    const bool completed = !cancel_;
    listener_.scanFinished(completed);
    running_ = false;
}

} // namespace duplicity
