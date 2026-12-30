#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <memory>

namespace duplicity {

/* Opens any supported audio file read-only. nullptr when no decoder accepts it. */
std::unique_ptr<juce::AudioFormatReader> openAudio(const juce::File& file);

/* Space separated list of the extensions the application scans. */
const juce::String& audioExtensions();

} // namespace duplicity
