#pragma once
#include <juce_core/juce_core.h>

namespace duplicity {

/* Sends a file to the Recycle Bin, or fails. Never deletes permanently: JUCE's
   moveToTrash does on drives without a Recycle Bin (USB sticks, network shares). */
juce::String recycle(const juce::File& file);

} // namespace duplicity
