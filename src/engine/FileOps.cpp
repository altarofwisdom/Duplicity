#include "engine/FileOps.h"
#if JUCE_WINDOWS
 #include "engine/Recycle_win.h"
#endif

namespace duplicity::fileops {
namespace {

/* Rename on the same volume; across volumes copy, verify, then remove the source. */
bool relocate(const juce::File& from, const juce::File& to)
{
    if (to.exists()) return false;
    if (from.getVolumeSerialNumber() == to.getParentDirectory().getVolumeSerialNumber() && from.moveFileTo(to))
        return true;
    if (!from.copyFileTo(to)) { to.deleteFile(); return false; }          // `to` is our own partial copy
    if (!from.hasIdenticalContentTo(to)) { to.deleteFile(); return false; }
    if (!from.deleteFile()) { to.deleteFile(); return false; }            // verified copy exists until here
    return true;
}

} // namespace

juce::String trash(const juce::File& file)
{
    if (!file.existsAsFile()) return "The file no longer exists";
   #if JUCE_WINDOWS
    return recycle(file);
   #else
    if (!file.moveToTrash()) return "This drive has no Trash, or the file is protected. Nothing was deleted.";
    return {};
   #endif
}

juce::String move(const juce::File& file, const juce::File& folder, juce::File& moved)
{
    if (!file.existsAsFile()) return "The file no longer exists";
    if (!folder.isDirectory() && folder.createDirectory().failed()) return "Cannot create the destination folder";
    if (file.getParentDirectory() == folder) return "The file is already in that folder";
    auto target = folder.getChildFile(file.getFileName());
    if (target.exists())
        target = folder.getNonexistentChildFile(file.getFileNameWithoutExtension(), file.getFileExtension(), true);
    if (!relocate(file, target)) return "The file could not be moved";
    moved = target;
    return {};
}

juce::String swap(const juce::File& a, const juce::File& b, juce::File& newA, juce::File& newB)
{
    if (!a.existsAsFile() || !b.existsAsFile()) return "One of the files no longer exists";
    const auto dirA = a.getParentDirectory(), dirB = b.getParentDirectory();
    if (dirA == dirB) return "Both files are in the same folder";
    newA = dirB.getChildFile(a.getFileName());
    newB = dirA.getChildFile(b.getFileName());
    if ((newA.exists() && newA != b) || (newB.exists() && newB != a))
        return "A third file with the same name is in the way";

    const auto parked = dirA.getNonexistentChildFile(a.getFileNameWithoutExtension() + ".swapping", a.getFileExtension(), false);
    if (!relocate(a, parked)) return "The files could not be swapped";
    if (!relocate(b, newB)) {
        relocate(parked, a);
        return "The files could not be swapped";
    }
    if (!relocate(parked, newA)) {
        relocate(newB, b);
        relocate(parked, a);
        return "The files could not be swapped";
    }
    return {};
}

juce::String rename(const juce::File& file, const juce::String& newName, juce::File& renamed)
{
    if (newName.isEmpty() || newName.containsAnyOf("/\\") || newName == "." || newName == "..")
        return "That is not a valid file name";
    const auto target = file.getSiblingFile(newName);
    if (target == file) { renamed = file; return {}; }
    if (target.exists() && !target.getFullPathName().equalsIgnoreCase(file.getFullPathName()))
        return "A file with that name already exists";
    if (!file.moveFileTo(target)) return "The file could not be renamed";
    renamed = target;
    return {};
}

} // namespace duplicity::fileops
