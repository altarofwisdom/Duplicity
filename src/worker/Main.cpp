/* Decoder worker (DES-ARCH-003): one file per process, so a crash or hang loses only that file.
   Usage: duplicity-worker <audio file> <output file>
          duplicity-worker --verify <file A> <file B> <offset in frames> <output file>
   Exit 0: the output holds the serialised track. Exit 2: the output holds an error message. */
#include "core/Serialize.h"
#include "decode/Extract.h"

#if JUCE_WINDOWS
int wmain(int argc, wchar_t* argv[])   // the ANSI arguments of main() would damage accented file names
{
    const auto argument = [argv](int i) { return juce::String(argv[i]); };
#else
int main(int argc, char* argv[])
{
    const auto argument = [argv](int i) { return juce::String::fromUTF8(argv[i]); };
#endif
    if (argc == 6 && argument(1) == "--verify") {
        const float share = duplicity::verifyFiles(juce::File { argument(2) }, juce::File { argument(3) },
                                             argument(4).getIntValue());
        return juce::File { argument(5) }.replaceWithText(juce::String(share, 6)) ? 0 : 1;
    }
    if (argc != 3) return 1;
    const juce::File input { argument(1) };
    const juce::File output { argument(2) };
    juce::String error;
    const auto track = duplicity::extractTrack(input, error);
    if (!track) {
        output.replaceWithText(error);
        return 2;
    }
    const auto bytes = duplicity::serialize(*track);
    return output.replaceWithData(bytes.data(), bytes.size()) ? 0 : 1;
}
