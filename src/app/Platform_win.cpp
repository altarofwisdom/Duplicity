#include "app/Platform.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <windows.h>
#include <dwmapi.h>
#include <shobjidl.h>

namespace dupplatform {
namespace {

HWND mainWindow()
{
    auto& desktop = juce::Desktop::getInstance();
    if (desktop.getNumComponents() == 0) return nullptr;
    auto* peer = desktop.getComponent(0)->getPeer();
    return peer != nullptr ? static_cast<HWND>(peer->getNativeHandle()) : nullptr;
}

} // namespace

/* Not available: JUCE gives no access to the WebView2 setting that releases drops. */
bool passFileDropsToWindow(juce::Component&) { return false; }

void setDockProgress(int percent)
{
    static ITaskbarList3* taskbar = [] {
        ITaskbarList3* t = nullptr;
        if (FAILED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&t))) || FAILED(t->HrInit()))
            t = nullptr;
        return t;
    }();
    if (const HWND window = mainWindow(); taskbar != nullptr && window != nullptr) {
        taskbar->SetProgressState(window, percent < 0 ? TBPF_NOPROGRESS : TBPF_NORMAL);
        if (percent >= 0) taskbar->SetProgressValue(window, static_cast<ULONGLONG>(percent), 100);
    }
}

void setAppearance(bool dark)
{
    if (const HWND window = mainWindow()) {
        const BOOL value = dark;
        DwmSetWindowAttribute(window, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &value, sizeof(value));
    }
}

} // namespace dupplatform
