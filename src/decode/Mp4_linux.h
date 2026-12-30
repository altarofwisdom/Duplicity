#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <memory>

namespace duplicity {

/* AAC (FAAD2) and ALAC (Apple's decoder) in MP4 files, and raw ADTS .aac files.
   nullptr when the file cannot be read. */
std::unique_ptr<juce::AudioFormatReader> openMp4(const juce::File& file);

} // namespace duplicity
