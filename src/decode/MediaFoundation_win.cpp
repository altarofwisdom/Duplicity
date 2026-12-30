#include "decode/MediaFoundation_win.h"
#if JUCE_WINDOWS
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <propvarutil.h>
#include <wrl/client.h>

namespace duplicity {
namespace {

using Microsoft::WRL::ComPtr;
constexpr DWORD kAudio = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);

class MediaFoundationReader : public juce::AudioFormatReader {
public:
    static std::unique_ptr<juce::AudioFormatReader> open(const juce::File& file)
    {
        // Started once for the life of the process.
        static const bool started = [] {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            return SUCCEEDED(MFStartup(MF_VERSION));
        }();
        if (!started) return nullptr;
        auto reader = std::unique_ptr<MediaFoundationReader>(new MediaFoundationReader());
        return reader->initialise(file) ? std::move(reader) : nullptr;
    }

    bool readSamples(int* const* dest, int numDest, int startOffset, juce::int64 start, int count) override
    {
        if (start != position_ && !seek(start)) return false;
        const int channels = static_cast<int>(numChannels);
        int done = 0;
        while (done < count) {
            if (used_ >= pending_.size() && !fill()) break;
            const int available = static_cast<int>((pending_.size() - used_) / static_cast<size_t>(channels));
            const int n = juce::jmin(available, count - done);
            for (int c = 0; c < numDest; ++c)
                if (auto* out = reinterpret_cast<float*>(dest[c]))
                    for (int i = 0; i < n; ++i)
                        out[startOffset + done + i] = pending_[used_ + static_cast<size_t>(i * channels + juce::jmin(c, channels - 1))];
            used_ += static_cast<size_t>(n * channels);
            done += n;
        }
        position_ = start + done;
        for (int c = 0; c < numDest; ++c)
            if (auto* out = reinterpret_cast<float*>(dest[c]))
                juce::FloatVectorOperations::clear(out + startOffset + done, count - done);
        return true;
    }

private:
    MediaFoundationReader() : juce::AudioFormatReader(nullptr, "Media Foundation") {}

    bool initialise(const juce::File& file)
    {
        if (FAILED(MFCreateSourceReaderFromURL(file.getFullPathName().toWideCharPointer(), nullptr, &source_))) return false;
        source_->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE);
        if (FAILED(source_->SetStreamSelection(kAudio, TRUE))) return false;

        UINT32 depth = 0;
        ComPtr<IMFMediaType> native;
        if (SUCCEEDED(source_->GetNativeMediaType(kAudio, 0, &native))) native->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &depth);

        ComPtr<IMFMediaType> wanted, actual;
        if (FAILED(MFCreateMediaType(&wanted))) return false;
        wanted->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        wanted->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float);
        if (FAILED(source_->SetCurrentMediaType(kAudio, nullptr, wanted.Get()))
            || FAILED(source_->GetCurrentMediaType(kAudio, &actual))) return false;
        UINT32 channels = 0, rate = 0;
        actual->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &channels);
        actual->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate);

        PROPVARIANT duration;
        PropVariantInit(&duration);
        if (FAILED(source_->GetPresentationAttribute(static_cast<DWORD>(MF_SOURCE_READER_MEDIASOURCE), MF_PD_DURATION, &duration))) return false;
        const auto hundredNanoseconds = static_cast<double>(duration.uhVal.QuadPart);
        PropVariantClear(&duration);
        if (channels == 0 || rate == 0) return false;

        sampleRate = rate;
        numChannels = channels;
        bitsPerSample = depth > 0 ? depth : 16;
        usesFloatingPointData = true;
        lengthInSamples = static_cast<juce::int64>(hundredNanoseconds * rate / 1.0e7 + 0.5);
        return true;
    }

    /* Decodes the next packet. */
    bool fill()
    {
        pending_.clear();
        used_ = 0;
        while (pending_.empty()) {
            DWORD flags = 0;
            LONGLONG time = 0;
            ComPtr<IMFSample> sample;
            if (FAILED(source_->ReadSample(kAudio, 0, nullptr, &flags, &time, &sample))) return false;
            if (flags & MF_SOURCE_READERF_ENDOFSTREAM) return false;
            if (sample == nullptr) continue;
            ComPtr<IMFMediaBuffer> buffer;
            BYTE* data = nullptr;
            DWORD bytes = 0;
            if (FAILED(sample->ConvertToContiguousBuffer(&buffer)) || FAILED(buffer->Lock(&data, nullptr, &bytes))) return false;
            pending_.assign(reinterpret_cast<const float*>(data), reinterpret_cast<const float*>(data) + bytes / sizeof(float));
            buffer->Unlock();
            if (skipTo_ >= 0) {   // after a seek, drop what precedes the requested sample
                const auto first = static_cast<juce::int64>(static_cast<double>(time) * sampleRate / 1.0e7 + 0.5);
                const auto frames = static_cast<juce::int64>(pending_.size() / numChannels);
                const auto drop = juce::jlimit<juce::int64>(0, frames, skipTo_ - first);
                pending_.erase(pending_.begin(), pending_.begin() + static_cast<std::ptrdiff_t>(drop * numChannels));
                if (!pending_.empty()) skipTo_ = -1;
            }
        }
        return true;
    }

    bool seek(juce::int64 sample)
    {
        PROPVARIANT where;
        InitPropVariantFromInt64(static_cast<LONGLONG>(static_cast<double>(sample) * 1.0e7 / sampleRate), &where);
        const bool ok = SUCCEEDED(source_->SetCurrentPosition(GUID_NULL, where));
        PropVariantClear(&where);
        pending_.clear();
        used_ = 0;
        skipTo_ = sample;
        position_ = sample;
        return ok;
    }

    ComPtr<IMFSourceReader> source_;
    std::vector<float> pending_;
    size_t used_ = 0;
    juce::int64 position_ = 0, skipTo_ = -1;
};

} // namespace

std::unique_ptr<juce::AudioFormatReader> openWithMediaFoundation(const juce::File& file)
{
    return MediaFoundationReader::open(file);
}

} // namespace duplicity
#endif
