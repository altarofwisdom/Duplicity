#include "decode/Extract.h"
#include "core/Features.h"
#include "core/Waveform.h"
#include "decode/Decoders.h"
#include <aifffile.h>
#include <fileref.h>
#include <id3v2tag.h>
#include <mp4file.h>
#include <mpegfile.h>
#include <popularimeterframe.h>
#include <tag.h>
#include <tpropertymap.h>
#include <wavfile.h>

namespace duplicity {
namespace {

std::string text(const TagLib::String& s) { return s.to8Bit(true); }
TagLib::String wide(const std::string& s) { return TagLib::String(s, TagLib::String::UTF8); }

TagLib::FileRef openTags(const juce::File& file, bool properties)
{
   #if JUCE_WINDOWS
    return TagLib::FileRef(file.getFullPathName().toWideCharPointer(), properties);
   #else
    return TagLib::FileRef(file.getFullPathName().toRawUTF8(), properties);
   #endif
}

std::string property(const TagLib::PropertyMap& map, const char* key)
{
    const auto it = map.find(key);
    return it == map.end() || it->second.isEmpty() ? std::string() : text(it->second.front());
}

/* 0-255 popularimeter value to stars, on the scale most taggers use. */
int starsFromByte(int v)
{
    if (v <= 0) return 0;
    return v < 32 ? 1 : v < 96 ? 2 : v < 160 ? 3 : v < 225 ? 4 : 5;
}

/* RATING: "****", 1..5 stars, or a 0..255 value. */
int starsFromRating(const std::string& s)
{
    if (s.empty()) return 0;
    if (s.find_first_not_of('*') == std::string::npos) return juce::jmin(5, static_cast<int>(s.size()));
    const double v = juce::String(s).getDoubleValue();
    return v <= 5.0 ? juce::jlimit(0, 5, juce::roundToInt(v)) : starsFromByte(juce::roundToInt(v));
}

/* FMPS_RATING: 0..1 by specification; some taggers write 0..5. */
int starsFromFmps(const std::string& s)
{
    if (s.empty()) return 0;
    const double v = juce::String(s).getDoubleValue();
    return juce::jlimit(0, 5, juce::roundToInt(v <= 1.0 ? v * 5.0 : v));
}

/* Rating stored as an ID3v2 popularimeter frame (MP3, AIFF, WAV). */
int popularimeterStars(TagLib::File* file)
{
    TagLib::ID3v2::Tag* tag = nullptr;
    if (auto* mpeg = dynamic_cast<TagLib::MPEG::File*>(file)) tag = mpeg->ID3v2Tag(false);
    else if (auto* aiff = dynamic_cast<TagLib::RIFF::AIFF::File*>(file)) tag = aiff->tag();
    else if (auto* wav = dynamic_cast<TagLib::RIFF::WAV::File*>(file)) tag = wav->ID3v2Tag();
    if (tag == nullptr) return 0;
    for (auto* frame : tag->frameList("POPM"))
        if (auto* popularimeter = dynamic_cast<TagLib::ID3v2::PopularimeterFrame*>(frame))
            if (popularimeter->rating() > 0) return starsFromByte(popularimeter->rating());
    return 0;
}

/* Some DJ software stores the key or the energy as an encoded block in a tag of the same name. */
bool isEncodedBlock(const std::string& s) { return s.rfind("eyJ", 0) == 0; }

Tags tagsFrom(const TagLib::FileRef& ref)
{
    Tags t;
    if (ref.isNull()) return t;
    const auto map = ref.file()->properties();
    t.title = property(map, "TITLE");
    t.artist = property(map, "ARTIST");
    t.album = property(map, "ALBUM");
    t.year = property(map, "DATE");
    t.track = property(map, "TRACKNUMBER");
    t.genre = property(map, "GENRE");
    t.comment = property(map, "COMMENT");
    t.bpm = static_cast<float>(juce::String(property(map, "BPM")).getDoubleValue());
    t.key = property(map, "INITIALKEY");
    if (t.key.empty()) {
        const auto alternative = property(map, "KEY");
        if (!isEncodedBlock(alternative)) t.key = alternative;
    }
    t.energy = juce::String(property(map, "ENERGYLEVEL")).getIntValue();
    if (t.energy == 0) {
        const auto alternative = property(map, "ENERGY");
        if (!alternative.empty() && alternative.find_first_not_of("0123456789") == std::string::npos) t.energy = juce::String(alternative).getIntValue();
    }
    t.rating = starsFromRating(property(map, "RATING"));
    if (t.rating == 0) t.rating = starsFromFmps(property(map, "FMPS_RATING"));
    if (t.rating == 0) t.rating = popularimeterStars(ref.file());
    return t;
}

/* The codec, not the extension, decides whether a file is lossless. */
void identify(const juce::File& file, const TagLib::FileRef& ref, AudioInfo& info)
{
    const auto e = file.getFileExtension().toLowerCase().substring(1);
    if (e == "flac" || e == "fla") { info.format = "FLAC"; info.lossless = true; }
    else if (e == "wav") { info.format = "WAV"; info.lossless = true; }
    else if (e == "aif" || e == "aiff" || e == "aifc") { info.format = "AIFF"; info.lossless = true; }
    else if (e == "wv") { info.format = "WavPack"; info.lossless = true; }
    else if (e == "mp3") info.format = "MP3";
    else if (e == "opus") info.format = "Opus";
    else if (e == "ogg" || e == "oga") info.format = "Ogg";
    else if (e == "wma") info.format = "WMA";
    else info.format = e.toUpperCase().toStdString();

    if (e == "m4a" || e == "mp4" || e == "aac" || e == "caf") {
        info.format = "AAC";
        if (!ref.isNull())
            if (auto* mp4 = dynamic_cast<TagLib::MP4::File*>(ref.file()))
                if (mp4->audioProperties() != nullptr && mp4->audioProperties()->codec() == TagLib::MP4::Properties::ALAC) {
                    info.format = "ALAC";
                    info.lossless = true;
                    info.bitDepth = mp4->audioProperties()->bitsPerSample();
                }
    }
}

} // namespace

std::optional<Track> extractTrack(const juce::File& file, juce::String& error)
{
    auto reader = openAudio(file);
    if (reader == nullptr || reader->sampleRate <= 0 || reader->numChannels == 0 || reader->lengthInSamples <= 0) {
        error = "No decoder accepts this file";
        return std::nullopt;
    }

    Track t;
    t.path = file.getFullPathName().toStdString();
    t.size = file.getSize();
    t.mtime = file.getLastModificationTime().toMilliseconds();
    t.info.sampleRate = static_cast<int>(reader->sampleRate);
    t.info.channels = static_cast<int>(reader->numChannels);
    t.info.bitDepth = static_cast<int>(reader->bitsPerSample);

    const int channels = juce::jmin(2, t.info.channels);
    FeatureExtractor extractor(reader->sampleRate, channels);
    constexpr int block = 32768;
    juce::AudioBuffer<float> buffer(channels, block);
    juce::int64 position = 0;
    while (position < reader->lengthInSamples) {
        const int n = static_cast<int>(juce::jmin<juce::int64>(block, reader->lengthInSamples - position));
        if (!reader->read(&buffer, 0, n, position, true, channels > 1)) {
            error = "Decoding failed at sample " + juce::String(position);
            return std::nullopt;
        }
        extractor.process(buffer.getArrayOfReadPointers(), n);
        position += n;
    }
    extractor.finish(t.features, t.measures);
    t.info.duration = static_cast<double>(reader->lengthInSamples) / reader->sampleRate;

    const auto ref = openTags(file, true);
    t.tags = tagsFrom(ref);
    identify(file, ref, t.info);
    if (!ref.isNull() && ref.audioProperties() != nullptr)
        t.info.bitrate = ref.audioProperties()->bitrate();
    if (t.info.bitrate <= 0 && t.info.duration > 0)
        t.info.bitrate = static_cast<int>(static_cast<double>(t.size) * 8.0 / t.info.duration / 1000.0);
    return t;
}

Tags readTags(const juce::File& file) { return tagsFrom(openTags(file, false)); }

namespace {

bool loadMono(const juce::File& file, std::vector<float>& out)
{
    auto reader = openAudio(file);
    if (reader == nullptr || reader->sampleRate <= 0 || reader->numChannels == 0) return false;
    const int channels = juce::jmin(2, static_cast<int>(reader->numChannels));
    Resampler resampler(reader->sampleRate, kFeatureRate);
    constexpr int block = 32768;
    juce::AudioBuffer<float> buffer(channels, block);
    std::vector<float> mono(block);
    for (juce::int64 position = 0; position < reader->lengthInSamples; position += block) {
        const int n = static_cast<int>(juce::jmin<juce::int64>(block, reader->lengthInSamples - position));
        if (!reader->read(&buffer, 0, n, position, true, channels > 1)) return false;
        for (int i = 0; i < n; ++i)
            mono[static_cast<size_t>(i)] = channels > 1 ? 0.5f * (buffer.getSample(0, i) + buffer.getSample(1, i)) : buffer.getSample(0, i);
        resampler.process(mono.data(), n, out);
    }
    resampler.flush(out);
    return true;
}

} // namespace

float verifyFiles(const juce::File& a, const juce::File& b, int offsetFrames)
{
    std::vector<float> first, second;
    if (!loadMono(a, first) || !loadMono(b, second)) return -1.0f;
    return waveformMatch(first, second, static_cast<long>(offsetFrames) * kHop);
}

bool writeTags(const juce::File& file, const Tags& tags, juce::String& error)
{
    juce::TemporaryFile temporary(file);
    const auto copy = temporary.getFile();
    if (!file.copyFileTo(copy)) { error = "Cannot create a working copy"; return false; }
    {
        auto ref = openTags(copy, false);
        if (ref.isNull()) { error = "This format does not carry tags"; return false; }
        auto map = ref.file()->properties();
        const auto set = [&map](const char* key, const std::string& value) {
            if (value.empty()) map.erase(key);
            else map.replace(key, TagLib::StringList(wide(value)));
        };
        set("TITLE", tags.title);
        set("ARTIST", tags.artist);
        set("ALBUM", tags.album);
        set("DATE", tags.year);
        set("TRACKNUMBER", tags.track);
        set("GENRE", tags.genre);
        set("COMMENT", tags.comment);
        ref.file()->setProperties(map);
        if (!ref.save()) { error = "The tags could not be saved"; return false; }
    }
    if (readTags(copy).title != tags.title || openAudio(copy) == nullptr) { error = "The rewritten file did not read back correctly"; return false; }
    if (!temporary.overwriteTargetFileWithTemporary()) { error = "Cannot replace the original file"; return false; }
    return true;
}

} // namespace duplicity
