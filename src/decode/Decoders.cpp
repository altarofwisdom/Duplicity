#include "decode/Decoders.h"
#if JUCE_WINDOWS
 #include "decode/MediaFoundation_win.h"
#elif JUCE_LINUX
 #include "decode/Mp4_linux.h"
#endif
#if ! JUCE_MAC
 #include "decode/Mp3.h"
#endif
#include <opusfile.h>
#include <wavpack.h>

namespace duplicity {
namespace {

/* Opus (libopusfile, BSD). */
class OpusReader : public juce::AudioFormatReader {
public:
    static std::unique_ptr<OpusReader> open(const juce::File& file)
    {
        int error = 0;
        OggOpusFile* handle = op_open_file(file.getFullPathName().toRawUTF8(), &error);
        if (handle == nullptr) return nullptr;
        return std::unique_ptr<OpusReader>(new OpusReader(handle));
    }
    ~OpusReader() override { op_free(file_); }

    bool readSamples(int* const* dest, int numDest, int startOffset, juce::int64 start, int count) override
    {
        if (op_pcm_tell(file_) != start && op_pcm_seek(file_, start) != 0) return false;
        const int channels = static_cast<int>(numChannels);
        std::vector<float> buffer(static_cast<size_t>(5760 * channels));
        int done = 0;
        while (done < count) {
            int link = 0;
            const int wanted = juce::jmin(5760, count - done) * channels;
            const int got = op_read_float(file_, buffer.data(), wanted, &link);
            if (got <= 0) break;
            const int linkChannels = op_channel_count(file_, link);
            for (int c = 0; c < numDest; ++c)
                if (auto* out = reinterpret_cast<float*>(dest[c]))
                    for (int i = 0; i < got; ++i)
                        out[startOffset + done + i] = buffer[static_cast<size_t>(i * linkChannels + juce::jmin(c, linkChannels - 1))];
            done += got;
        }
        for (int c = 0; c < numDest; ++c)
            if (auto* out = reinterpret_cast<float*>(dest[c]))
                juce::FloatVectorOperations::clear(out + startOffset + done, count - done);
        return true;
    }

private:
    explicit OpusReader(OggOpusFile* handle) : juce::AudioFormatReader(nullptr, "Opus file"), file_(handle)
    {
        sampleRate = 48000;
        numChannels = static_cast<unsigned int>(op_channel_count(file_, -1));
        lengthInSamples = juce::jmax<juce::int64>(0, op_pcm_total(file_, -1));
        bitsPerSample = 32;
        usesFloatingPointData = true;
    }
    OggOpusFile* file_;
};

/* WavPack (libwavpack, BSD). */
class WavPackReader : public juce::AudioFormatReader {
public:
    static std::unique_ptr<WavPackReader> open(const juce::File& file)
    {
        char error[128] = {};
        WavpackContext* context = WavpackOpenFileInput(file.getFullPathName().toRawUTF8(), error,
                                                       OPEN_NORMALIZE | OPEN_WVC | OPEN_FILE_UTF8 | OPEN_2CH_MAX, 0);
        if (context == nullptr) return nullptr;
        return std::unique_ptr<WavPackReader>(new WavPackReader(context));
    }
    ~WavPackReader() override { WavpackCloseFile(context_); }

    bool readSamples(int* const* dest, int numDest, int startOffset, juce::int64 start, int count) override
    {
        if (start != position_) {
            if (!WavpackSeekSample64(context_, start)) return false;
            position_ = start;
        }
        const int channels = static_cast<int>(numChannels);
        std::vector<int32_t> buffer(static_cast<size_t>(4096 * channels));
        const bool isFloat = (WavpackGetMode(context_) & MODE_FLOAT) != 0;
        const float scale = 1.0f / static_cast<float>(1u << (WavpackGetBytesPerSample(context_) * 8 - 1));
        int done = 0;
        while (done < count) {
            const int got = static_cast<int>(WavpackUnpackSamples(context_, buffer.data(), static_cast<uint32_t>(juce::jmin(4096, count - done))));
            if (got <= 0) break;
            for (int c = 0; c < numDest; ++c)
                if (auto* out = reinterpret_cast<float*>(dest[c]))
                    for (int i = 0; i < got; ++i) {
                        const int32_t raw = buffer[static_cast<size_t>(i * channels + juce::jmin(c, channels - 1))];
                        float value;
                        if (isFloat) std::memcpy(&value, &raw, sizeof(value));
                        else value = static_cast<float>(raw) * scale;
                        out[startOffset + done + i] = value;
                    }
            done += got;
            position_ += got;
        }
        for (int c = 0; c < numDest; ++c)
            if (auto* out = reinterpret_cast<float*>(dest[c]))
                juce::FloatVectorOperations::clear(out + startOffset + done, count - done);
        return true;
    }

private:
    explicit WavPackReader(WavpackContext* context) : juce::AudioFormatReader(nullptr, "WavPack file"), context_(context)
    {
        sampleRate = WavpackGetSampleRate(context_);
        numChannels = static_cast<unsigned int>(WavpackGetReducedChannels(context_));
        lengthInSamples = WavpackGetNumSamples64(context_);
        bitsPerSample = static_cast<unsigned int>(WavpackGetBitsPerSample(context_));
        usesFloatingPointData = true;
    }
    WavpackContext* context_;
    juce::int64 position_ = 0;
};

} // namespace

std::unique_ptr<juce::AudioFormatReader> openAudio(const juce::File& file)
{
    if (!file.existsAsFile()) return nullptr;
    const auto extension = file.getFileExtension().toLowerCase();
    if (extension == ".opus") return OpusReader::open(file);
    if (extension == ".wv") return WavPackReader::open(file);
   #if ! JUCE_MAC
    if (extension == ".mp3") return openMp3(file);
   #endif

   #if JUCE_WINDOWS
    // JUCE does not decode AAC or ALAC on Windows.
    if (extension == ".m4a" || extension == ".mp4" || extension == ".aac") return openWithMediaFoundation(file);
   #elif JUCE_LINUX
    if (extension == ".m4a" || extension == ".mp4" || extension == ".aac") return openMp4(file);
   #endif

    // WAV, AIFF, FLAC, Ogg Vorbis, MP3, plus the system codecs (AAC, ALAC; WMA on Windows).
    juce::AudioFormatManager manager;
    manager.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(manager.createReaderFor(file));
    if (reader == nullptr && extension == ".ogg") return OpusReader::open(file);
    return reader;
}

const juce::String& audioExtensions()
{
   #if JUCE_WINDOWS
    static const juce::String list = "wav aif aiff flac fla ogg oga opus mp3 m4a mp4 aac wma wv";
   #elif JUCE_LINUX
    static const juce::String list = "wav aif aiff flac fla ogg oga opus mp3 m4a mp4 aac wv";
   #else
    static const juce::String list = "wav aif aiff aifc caf flac fla ogg oga opus mp3 m4a mp4 aac wv";
   #endif
    return list;
}

} // namespace duplicity
