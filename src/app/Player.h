#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_utils/juce_audio_utils.h>

namespace duplicity {

/* DES-ARCH-012: a read-ahead thread decodes; the audio callback only copies. */
class Player {
public:
    Player() = default;
    ~Player();

    juce::String load(const juce::File& file);   // empty on success; starts playing
    void toggle();
    void stop();
    void seek(double seconds);
    void setVolume(double zeroToOne);
    double position() const { return transport_.getCurrentPosition(); }
    double duration() const { return transport_.getLengthInSeconds(); }
    bool playing() const { return transport_.isPlaying(); }

private:
    juce::TimeSliceThread readAhead_ { "Player read-ahead" };
    juce::AudioDeviceManager devices_;
    juce::AudioSourcePlayer output_;
    std::unique_ptr<juce::AudioFormatReaderSource> source_;
    juce::AudioTransportSource transport_;
    bool ready_ = false;
};

} // namespace duplicity
