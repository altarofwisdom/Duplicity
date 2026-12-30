#pragma once
#include "core/Types.h"
#include <juce_core/juce_core.h>
#include <optional>

namespace duplicity {

/* Reads info, tags, features and measurements of one file. Never modifies it. */
std::optional<Track> extractTrack(const juce::File& file, juce::String& error);

Tags readTags(const juce::File& file);

/* Decodes both files and compares their waveforms. Negative when a file cannot be read. */
float verifyFiles(const juce::File& a, const juce::File& b, int offsetFrames);

/* Writes to a copy, checks it reads back, then replaces the original (REQ-TAG-001). */
bool writeTags(const juce::File& file, const Tags& tags, juce::String& error);

} // namespace duplicity
