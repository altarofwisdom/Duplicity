#include "app/Platform.h"

/* Linux offers no portable equivalent: the title bar belongs to the window manager,
   there is no common task bar progress, and the web view keeps file drops. */
namespace dupplatform {

bool passFileDropsToWindow(juce::Component&) { return false; }
void setDockProgress(int) {}
void setAppearance(bool) {}

} // namespace dupplatform
