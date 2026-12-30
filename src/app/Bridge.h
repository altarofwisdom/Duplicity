#pragma once
#include "app/Player.h"
#include "engine/Library.h"
#include <juce_gui_extra/juce_gui_extra.h>
#include <mutex>
#include <vector>

namespace duplicity {

/* The web interface and its link to the engine. The page calls api(method, parameters);
   no business logic lives in the page. */
class Bridge : public juce::Component, public juce::FileDragAndDropTarget {
public:
    Bridge();
    ~Bridge() override = default;

    void resized() override { web_->setBounds(getLocalBounds()); }
    void menuCommand(const juce::String& command);
    bool isInterestedInFileDrag(const juce::StringArray&) override { return true; }
    void filesDropped(const juce::StringArray& files, int, int) override
    {
        for (const auto& f : files) library_->addFolder(juce::File(f));
    }

private:
    using Completion = juce::WebBrowserComponent::NativeFunctionCompletion;

    void handle(const juce::String& method, const juce::var& p, Completion done);
    juce::var state();
    juce::var results();
    void buildResults(Completion done);
    std::optional<juce::WebBrowserComponent::Resource> resultsResource();
    juce::var trackJson(int id, const Track& track, const std::vector<ScanFolder>& folders) const;
    void choose(const juce::String& title, const juce::File& start, const juce::String& filter, int flags,
                std::function<void(juce::Array<juce::File>)> then);
    void plot(const juce::var& p, Completion done);
    void applyAppearance();

    std::unique_ptr<Library> library_;
    Player player_;
    int playingId_ = 0;
    juce::File resultsFile_;
    std::unique_ptr<juce::FileChooser> chooser_;
    std::unique_ptr<juce::WebBrowserComponent> web_;
    std::mutex resultsMutex_;
    std::vector<std::byte> resultsBlob_;
    juce::ThreadPool resultsPool_ { juce::ThreadPoolOptions {}.withNumberOfThreads(1) };
    juce::ThreadPool background_ { juce::ThreadPoolOptions {}.withNumberOfThreads(1) };
};

} // namespace duplicity
