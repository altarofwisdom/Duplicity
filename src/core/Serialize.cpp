#include "core/Serialize.h"
#include <cstring>
#include <type_traits>

namespace duplicity {
namespace {

struct Writer {
    std::vector<std::uint8_t> out;
    std::uint32_t version = kFormatVersion;
    template <typename T> void value(const T& v)
    {
        static_assert(std::is_trivially_copyable_v<T>);
        const auto* p = reinterpret_cast<const std::uint8_t*>(&v);
        out.insert(out.end(), p, p + sizeof(T));
    }
    template <typename C> void block(const C& c)
    {
        value(static_cast<std::uint32_t>(c.size()));
        const auto* p = reinterpret_cast<const std::uint8_t*>(c.data());
        out.insert(out.end(), p, p + c.size() * sizeof(typename C::value_type));
    }
};

struct Reader {
    const std::uint8_t* p;
    size_t left;
    bool ok = true;
    std::uint32_t version = kFormatVersion;
    template <typename T> void value(T& v)
    {
        if (!ok || left < sizeof(T)) { ok = false; return; }
        std::memcpy(&v, p, sizeof(T));
        p += sizeof(T);
        left -= sizeof(T);
    }
    template <typename C> void block(C& c)
    {
        std::uint32_t n = 0;
        value(n);
        const size_t bytes = static_cast<size_t>(n) * sizeof(typename C::value_type);
        if (!ok || left < bytes) { ok = false; return; }
        c.resize(n);
        if (bytes) std::memcpy(c.data(), p, bytes);
        p += bytes;
        left -= bytes;
    }
};

template <typename Stream, typename T> void visit(Stream& s, T& t)
{
    s.block(t.path);
    s.value(t.size);
    s.value(t.mtime);
    s.value(t.info.duration);
    s.value(t.info.sampleRate);
    s.value(t.info.channels);
    s.value(t.info.bitDepth);
    s.value(t.info.bitrate);
    s.block(t.info.format);
    s.value(t.info.lossless);
    s.block(t.tags.title);
    s.block(t.tags.artist);
    s.block(t.tags.album);
    s.block(t.tags.year);
    s.block(t.tags.track);
    s.block(t.tags.genre);
    s.block(t.tags.comment);
    s.value(t.measures.clipping);
    s.value(t.measures.silence);
    s.value(t.measures.absMean);
    s.value(t.measures.minStep);
    s.value(t.measures.absMax);
    s.value(t.measures.maxFreq);
    s.value(t.measures.clicks);
    s.value(t.measures.spectrum);
    s.value(t.measures.wavePeak);
    s.value(t.measures.waveRms);
    s.block(t.features.fingerprint);
    s.block(t.features.bands);
    s.value(t.features.firstFrame);
    s.value(t.features.lastFrame);
    if (s.version >= 3) {
        s.block(t.tags.key);
        s.value(t.tags.bpm);
        s.value(t.tags.rating);
        s.value(t.tags.energy);
    }
}

} // namespace

std::vector<std::uint8_t> serialize(const Track& track)
{
    Writer w;
    w.value(kFormatVersion);
    Track copy = track;
    visit(w, copy);
    return std::move(w.out);
}

std::optional<Track> deserialize(const void* data, size_t size)
{
    Reader r { static_cast<const std::uint8_t*>(data), size };
    std::uint32_t version = 0;
    r.value(version);
    if (!r.ok || version < 2 || version > kFormatVersion) return std::nullopt;
    r.version = version;
    Track t;
    t.tags.current = version >= 3;   // an older entry has no BPM, rating, key or energy yet
    visit(r, t);
    if (!r.ok || t.features.bands.size() != t.features.fingerprint.size() * kBands
        || t.features.firstFrame < 0 || t.features.lastFrame > t.features.frames()
        || t.features.firstFrame > t.features.lastFrame)
        return std::nullopt;
    return t;
}

} // namespace duplicity
