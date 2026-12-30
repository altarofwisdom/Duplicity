#pragma once
#include <juce_core/juce_core.h>

namespace duplicity {

/* The only code allowed to change user files (DES-ARCH-010).
   Each function returns an empty string on success, otherwise the reason. */
namespace fileops {

juce::String trash(const juce::File& file);

/* Moves into `folder` without ever overwriting; `moved` receives the new location. */
juce::String move(const juce::File& file, const juce::File& folder, juce::File& moved);

/* The two files exchange their folders, completely or not at all. */
juce::String swap(const juce::File& a, const juce::File& b, juce::File& newA, juce::File& newB);

juce::String rename(const juce::File& file, const juce::String& newName, juce::File& renamed);

} // namespace fileops
} // namespace duplicity
