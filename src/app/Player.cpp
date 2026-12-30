#include "app/Player.h"
#include "decode/Decoders.h"

namespace duplicity {

Player::~Player()
{
    transport_.setSource(nullptr);
    output_.setSource(nullptr);
    if (ready_) devices_.removeAudioCallback(&output_);
    readAhead_.stopThread(2000);
}

juce::String Player::load(const juce::File& file)
{
    auto reader = openAudio(file);
    if (reader == nullptr) return "This file cannot be decoded";
    if (!ready_) {
        const auto error = devices_.initialiseWithDefaultDevices(0, 2);
        if (error.isNotEmpty()) return error;
        devices_.addAudioCallback(&output_);
        output_.setSource(&transport_);
        readAhead_.startThread(juce::Thread::Priority::high);
        ready_ = true;
    }
    transport_.stop();
    transport_.setSource(nullptr);
    const double rate = reader->sampleRate;
    source_ = std::make_unique<juce::AudioFormatReaderSource>(reader.release(), true);
    transport_.setSource(source_.get(), 65536, &readAhead_, rate, 2);
    transport_.start();
    return {};
}

void Player::toggle()
{
    if (source_ == nullptr) return;
    if (transport_.isPlaying()) {
        transport_.stop();
    } else {
        if (transport_.hasStreamFinished()) transport_.setPosition(0);
        transport_.start();
    }
}

void Player::stop() { transport_.stop(); }
void Player::seek(double seconds) { transport_.setPosition(juce::jlimit(0.0, duration(), seconds)); }
void Player::setVolume(double v) { transport_.setGain(static_cast<float>(juce::jlimit(0.0, 1.0, v))); }

} // namespace duplicity
