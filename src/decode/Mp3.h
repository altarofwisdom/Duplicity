#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <memory>

namespace duplicity {

/* MP3 through minimp3, used on Windows and Linux: JUCE's reader assumes 1152 samples per
   frame and fails on files at 24 kHz and below, which have 576. */
std::unique_ptr<juce::AudioFormatReader> openMp3(const juce::File& file);

} // namespace duplicity
