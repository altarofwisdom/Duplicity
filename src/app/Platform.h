#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace dupplatform {

/* True once the web view has been found and told to let file drops through. */
bool passFileDropsToWindow(juce::Component& component);

/* Percentage shown on the Dock icon; negative removes it. */
void setDockProgress(int percent);

/* Appearance of the native parts: title bar, menus, file dialogs. */
void setAppearance(bool dark);

} // namespace dupplatform
