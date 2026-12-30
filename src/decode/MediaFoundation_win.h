#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <memory>

namespace duplicity {

/* AAC and ALAC through Windows Media Foundation. nullptr when the file cannot be read. */
std::unique_ptr<juce::AudioFormatReader> openWithMediaFoundation(const juce::File& file);

} // namespace duplicity
