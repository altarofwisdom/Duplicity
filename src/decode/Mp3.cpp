#include "decode/Mp3.h"
#define MINIMP3_FLOAT_OUTPUT
#define MINIMP3_IMPLEMENTATION
#include <minimp3_ex.h>

namespace duplicity {
namespace {

class Mp3Reader : public juce::AudioFormatReader {
public:
    Mp3Reader() : juce::AudioFormatReader(nullptr, "MP3") {}
    ~Mp3Reader() override { if (open_) mp3dec_ex_close(&decoder_); }

    bool initialise(const juce::File& file)
    {
       #if JUCE_WINDOWS
        open_ = mp3dec_ex_open_w(&decoder_, file.getFullPathName().toWideCharPointer(), MP3D_SEEK_TO_SAMPLE) == 0;
       #else
        open_ = mp3dec_ex_open(&decoder_, file.getFullPathName().toRawUTF8(), MP3D_SEEK_TO_SAMPLE) == 0;
       #endif
        if (!open_ || decoder_.info.hz <= 0 || decoder_.info.channels <= 0 || decoder_.samples == 0) return false;
        sampleRate = decoder_.info.hz;
        numChannels = static_cast<unsigned int>(decoder_.info.channels);
        lengthInSamples = static_cast<juce::int64>(decoder_.samples / numChannels);
        bitsPerSample = 16;
        usesFloatingPointData = true;
        return true;
    }

    bool readSamples(int* const* dest, int numDest, int startOffset, juce::int64 start, int count) override
    {
        const int channels = static_cast<int>(numChannels);
        if (start != position_ && mp3dec_ex_seek(&decoder_, static_cast<uint64_t>(start) * numChannels) != 0) return false;
        buffer_.resize(static_cast<size_t>(count) * static_cast<size_t>(channels));
        const int done = static_cast<int>(mp3dec_ex_read(&decoder_, buffer_.data(), buffer_.size()) / static_cast<size_t>(channels));
        position_ = start + done;
        for (int c = 0; c < numDest; ++c)
            if (auto* out = reinterpret_cast<float*>(dest[c])) {
                for (int i = 0; i < done; ++i)
                    out[startOffset + i] = buffer_[static_cast<size_t>(i * channels + juce::jmin(c, channels - 1))];
                juce::FloatVectorOperations::clear(out + startOffset + done, count - done);
            }
        return true;
    }

private:
    mp3dec_ex_t decoder_ {};
    std::vector<float> buffer_;
    juce::int64 position_ = 0;
    bool open_ = false;
};

} // namespace

std::unique_ptr<juce::AudioFormatReader> openMp3(const juce::File& file)
{
    auto reader = std::make_unique<Mp3Reader>();
    if (!reader->initialise(file)) return nullptr;
    return reader;
}

} // namespace duplicity
