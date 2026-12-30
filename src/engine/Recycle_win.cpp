#include "engine/Recycle_win.h"
#if JUCE_WINDOWS
#include <windows.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <wrl/client.h>

namespace duplicity {

juce::String recycle(const juce::File& file)
{
    const juce::String noBin = "This drive has no Recycle Bin. Nothing was deleted.";
    const auto path = file.getFullPathName();
    wchar_t root[MAX_PATH] = {};
    if (!GetVolumePathNameW(path.toWideCharPointer(), root, MAX_PATH) || GetDriveTypeW(root) != DRIVE_FIXED) return noBin;
    SHQUERYRBINFO info = {};
    info.cbSize = sizeof(info);
    if (FAILED(SHQueryRecycleBinW(root, &info))) return noBin;

    const HRESULT initialised = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool done = false;
    {
        Microsoft::WRL::ComPtr<IFileOperation> operation;
        Microsoft::WRL::ComPtr<IShellItem> item;
        if (SUCCEEDED(CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&operation)))
            && SUCCEEDED(operation->SetOperationFlags(FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT
                                                      | FOFX_RECYCLEONDELETE | FOFX_EARLYFAILURE))
            && SUCCEEDED(SHCreateItemFromParsingName(path.toWideCharPointer(), nullptr, IID_PPV_ARGS(&item)))
            && SUCCEEDED(operation->DeleteItem(item.Get(), nullptr))
            && SUCCEEDED(operation->PerformOperations())) {
            BOOL aborted = FALSE;
            done = SUCCEEDED(operation->GetAnyOperationsAborted(&aborted)) && !aborted && !file.exists();
        }
    }
    if (SUCCEEDED(initialised)) CoUninitialize();
    return done ? juce::String() : juce::String("The file could not be moved to the Recycle Bin. Nothing was deleted.");
}

} // namespace duplicity
#endif
