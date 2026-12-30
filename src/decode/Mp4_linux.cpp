#include "decode/Mp4_linux.h"
#include "decode/Alac_linux.h"
#include <neaacdec.h>

namespace duplicity {
namespace {

struct Packet { juce::int64 offset; int size; };

struct Stream {
    std::vector<Packet> packets;
    std::vector<juce::uint8> config;     // AudioSpecificConfig, or the ALAC cookie
    juce::int64 duration = 0;            // in timescale units
    int timescale = 0;
    bool alac = false;
};

juce::uint32 be32(const juce::uint8* p) { return (juce::uint32) p[0] << 24 | (juce::uint32) p[1] << 16 | (juce::uint32) p[2] << 8 | p[3]; }
juce::uint64 be64(const juce::uint8* p) { return (juce::uint64) be32(p) << 32 | be32(p + 4); }
constexpr juce::uint32 tag(const char (&s)[5]) { return (juce::uint32) s[0] << 24 | (juce::uint32) s[1] << 16 | (juce::uint32) s[2] << 8 | (juce::uint32) s[3]; }

/* A view of one box's payload. */
struct Box { const juce::uint8* data = nullptr; size_t size = 0; juce::uint32 type = 0; };

/* Calls `visit` for every child box of a payload. */
template <typename Visit> void children(const juce::uint8* data, size_t size, Visit&& visit)
{
    size_t at = 0;
    while (at + 8 <= size) {
        juce::uint64 length = be32(data + at);
        size_t header = 8;
        if (length == 1 && at + 16 <= size) { length = be64(data + at + 8); header = 16; }
        else if (length == 0) length = size - at;
        if (length < header || length > size - at) return;
        visit(Box { data + at + header, (size_t) length - header, be32(data + at + 4) });
        at += (size_t) length;
    }
}

Box child(const Box& parent, juce::uint32 type)
{
    Box found;
    children(parent.data, parent.size, [&](const Box& b) { if (b.type == type && found.data == nullptr) found = b; });
    return found;
}

/* The AudioSpecificConfig inside the nested descriptors of an esds box. */
std::vector<juce::uint8> audioConfig(const Box& esds)
{
    size_t at = 4;
    const auto read = [&](int& type, size_t& length) {
        if (at >= esds.size) return false;
        type = esds.data[at++];
        length = 0;
        for (int i = 0; i < 4 && at < esds.size; ++i) {
            const auto byte = esds.data[at++];
            length = (length << 7) | (byte & 0x7f);
            if (!(byte & 0x80)) break;
        }
        return true;
    };
    int type = 0;
    size_t length = 0;
    while (read(type, length)) {
        if (type == 3) at += 3;                  // ES descriptor: id and flags
        else if (type == 4) at += 13;            // decoder configuration
        else if (type == 5 && at + length <= esds.size) return { esds.data + at, esds.data + at + length };
        else at += length;
    }
    return {};
}

bool parseSampleEntry(const Box& stsd, Stream& s)
{
    if (stsd.size < 8) return false;
    bool ok = false;
    children(stsd.data + 8, stsd.size - 8, [&](const Box& entry) {
        if (ok || entry.size < 28 || (entry.type != tag("mp4a") && entry.type != tag("alac"))) return;
        const int version = entry.data[8] << 8 | entry.data[9];
        const size_t fixed = 28 + (version == 1 ? 16 : version == 2 ? 36 : 0);
        if (entry.size < fixed) return;
        const Box inner { entry.data + fixed, entry.size - fixed, 0 };
        const auto wave = child(inner, tag("wave"));
        const auto& where = wave.data != nullptr ? wave : inner;
        s.alac = entry.type == tag("alac");
        if (s.alac) {
            const auto cookie = child(where, tag("alac"));
            if (cookie.size >= 28) s.config.assign(cookie.data + 4, cookie.data + cookie.size);
        } else {
            const auto esds = child(where, tag("esds"));
            if (esds.data != nullptr) s.config = audioConfig(esds);
        }
        ok = !s.config.empty();
    });
    return ok;
}

bool parseTrack(const Box& trak, Stream& s)
{
    const auto mdia = child(trak, tag("mdia"));
    const auto hdlr = child(mdia, tag("hdlr"));
    if (hdlr.size < 12 || be32(hdlr.data + 8) != tag("soun")) return false;
    const auto mdhd = child(mdia, tag("mdhd"));
    if (mdhd.size < 24) return false;
    const bool wide = mdhd.data[0] == 1;
    if (wide && mdhd.size < 32) return false;
    s.timescale = (int) be32(mdhd.data + (wide ? 20 : 12));
    s.duration = (juce::int64) (wide ? be64(mdhd.data + 24) : be32(mdhd.data + 16));

    const auto stbl = child(child(mdia, tag("minf")), tag("stbl"));
    if (!parseSampleEntry(child(stbl, tag("stsd")), s)) return false;

    const auto stsz = child(stbl, tag("stsz"));
    const auto stsc = child(stbl, tag("stsc"));
    auto stco = child(stbl, tag("stco"));
    const bool large = stco.data == nullptr;
    if (large) stco = child(stbl, tag("co64"));
    if (stsz.size < 12 || stsc.size < 8 || stco.size < 8) return false;

    const auto common = be32(stsz.data + 4);
    const auto count = be32(stsz.data + 8);
    if (common == 0 && stsz.size < 12 + (size_t) count * 4) return false;
    const auto chunks = be32(stco.data + 4);
    const auto runs = be32(stsc.data + 4);
    if (stco.size < 8 + (size_t) chunks * (large ? 8 : 4) || stsc.size < 8 + (size_t) runs * 12) return false;

    juce::uint32 sample = 0;
    for (juce::uint32 run = 0; run < runs && sample < count; ++run) {
        const auto* r = stsc.data + 8 + run * 12;
        const auto first = be32(r), perChunk = be32(r + 4);
        const auto last = run + 1 < runs ? be32(stsc.data + 8 + (run + 1) * 12) - 1 : chunks;
        for (auto chunk = first; chunk >= 1 && chunk <= last && chunk <= chunks && sample < count; ++chunk) {
            const auto* where = stco.data + 8 + (size_t) (chunk - 1) * (large ? 8 : 4);
            auto offset = (juce::int64) (large ? be64(where) : be32(where));
            for (juce::uint32 i = 0; i < perChunk && sample < count; ++i, ++sample) {
                const int size = (int) (common != 0 ? common : be32(stsz.data + 12 + (size_t) sample * 4));
                s.packets.push_back({ offset, size });
                offset += size;
            }
        }
    }
    return !s.packets.empty() && s.timescale > 0;
}

bool readMp4(juce::FileInputStream& input, Stream& s)
{
    // Only the movie header is loaded; the audio stays in the file.
    juce::int64 at = 0;
    const auto total = input.getTotalLength();
    while (at + 8 <= total) {
        juce::uint8 head[16] = {};
        input.setPosition(at);
        if (input.read(head, 16) < 8) return false;
        juce::uint64 length = be32(head);
        juce::int64 header = 8;
        if (length == 1) { length = be64(head + 8); header = 16; }
        else if (length == 0) length = (juce::uint64) (total - at);
        if (length < (juce::uint64) header || length > (juce::uint64) (total - at)) return false;
        if (be32(head + 4) == tag("moov")) {
            if (length > 256 * 1024 * 1024) return false;
            std::vector<juce::uint8> data((size_t) length - (size_t) header);
            input.setPosition(at + header);
            if (input.read(data.data(), (int) data.size()) != (int) data.size()) return false;
            bool found = false;
            children(data.data(), data.size(), [&](const Box& box) {
                if (!found && box.type == tag("trak")) found = parseTrack(box, s);
            });
            return found;
        }
        at += (juce::int64) length;
    }
    return false;
}

/* A raw .aac file: one ADTS header per packet. */
bool readAdts(juce::FileInputStream& input, Stream& s)
{
    juce::int64 at = 0;
    const auto total = input.getTotalLength();
    juce::uint8 head[7];
    while (at + 7 <= total) {
        input.setPosition(at);
        if (input.read(head, 7) != 7) break;
        if (head[0] != 0xff || (head[1] & 0xf6) != 0xf0) {
            if (at == 0 && head[0] == 'I' && head[1] == 'D' && head[2] == '3') {   // leading ID3 tag
                input.setPosition(6);
                juce::uint8 size[4];
                input.read(size, 4);
                at = 10 + ((size[0] & 0x7f) << 21 | (size[1] & 0x7f) << 14 | (size[2] & 0x7f) << 7 | (size[3] & 0x7f));
                continue;
            }
            break;
        }
        const int size = (head[3] & 3) << 11 | head[4] << 3 | head[5] >> 5;
        if (size < 7 || at + size > total) break;
        s.packets.push_back({ at, size });
        at += size;
    }
    return !s.packets.empty();
}

class Mp4Reader : public juce::AudioFormatReader {
public:
    Mp4Reader() : juce::AudioFormatReader(nullptr, "MP4 audio") {}
    ~Mp4Reader() override { if (aac_ != nullptr) NeAACDecClose(aac_); }

    bool initialise(const juce::File& file)
    {
        input_ = std::make_unique<juce::FileInputStream>(file);
        if (!input_->openedOk()) return false;
        adts_ = file.hasFileExtension("aac");
        if (!(adts_ ? readAdts(*input_, stream_) : readMp4(*input_, stream_))) return false;
        if (!openDecoder()) return false;

        // The first packet tells the real rate and channel count (HE-AAC doubles the rate).
        if (!decode(0)) return false;
        if (sampleRate <= 0 || numChannels == 0 || framesPerPacket_ <= 0) return false;
        usesFloatingPointData = true;
        lengthInSamples = stream_.duration > 0
            ? (juce::int64) ((double) stream_.duration * sampleRate / stream_.timescale + 0.5)
            : (juce::int64) stream_.packets.size() * framesPerPacket_;
        return true;
    }

    bool readSamples(int* const* dest, int numDest, int startOffset, juce::int64 start, int count) override
    {
        const int channels = (int) numChannels;
        int done = 0;
        while (done < count) {
            const juce::int64 wanted = start + done;
            const auto packet = (size_t) (wanted / framesPerPacket_);
            if (packet >= stream_.packets.size()) break;
            if ((juce::int64) packet != decoded_) {
                // After a jump AAC needs the previous packet to settle.
                if (!stream_.alac && (juce::int64) packet != decoded_ + 1 && packet > 0) {
                    NeAACDecPostSeekReset(aac_, (long) packet);
                    decode(packet - 1);
                }
                if (!decode(packet)) break;
            }
            const int offset = (int) (wanted % framesPerPacket_);
            const int available = (int) pcm_.size() / channels - offset;
            if (available <= 0) break;
            const int n = juce::jmin(available, count - done);
            for (int c = 0; c < numDest; ++c)
                if (auto* out = reinterpret_cast<float*>(dest[c]))
                    for (int i = 0; i < n; ++i)
                        out[startOffset + done + i] = pcm_[(size_t) ((offset + i) * channels + juce::jmin(c, channels - 1))];
            done += n;
        }
        for (int c = 0; c < numDest; ++c)
            if (auto* out = reinterpret_cast<float*>(dest[c]))
                juce::FloatVectorOperations::clear(out + startOffset + done, count - done);
        return true;
    }

private:
    bool openDecoder()
    {
        if (stream_.alac) {
            alac_ = std::make_unique<AlacPacketDecoder>();
            if (!alac_->open(stream_.config)) return false;
            sampleRate = alac_->sampleRate;
            numChannels = (unsigned int) alac_->channels;
            bitsPerSample = (unsigned int) alac_->bitDepth;
            framesPerPacket_ = alac_->framesPerPacket;
            return true;
        }
        aac_ = NeAACDecOpen();
        if (aac_ == nullptr) return false;
        if (auto* cfg = NeAACDecGetCurrentConfiguration(aac_)) {
            cfg->outputFormat = FAAD_FMT_FLOAT;
            cfg->downMatrix = 0;
            NeAACDecSetConfiguration(aac_, cfg);
        }
        bitsPerSample = 16;
        if (adts_) return true;
        unsigned long rate = 0;
        unsigned char ch = 0;
        if (NeAACDecInit2(aac_, stream_.config.data(), (unsigned long) stream_.config.size(), &rate, &ch) != 0)
            return false;
        keepFirstPacket();
        return true;
    }

    /* FAAD2 announces no samples for frame 0. Counting from 1 keeps the first packet, so that
       packet n always starts at sample n * framesPerPacket_. */
    void keepFirstPacket()
    {
        NeAACDecPostSeekReset(aac_, 1);
        aacInitialised_ = true;
    }

    bool decode(size_t packet)
    {
        const auto& p = stream_.packets[packet];
        if (p.size <= 0 || p.size > 1 << 20) return false;
        raw_.assign((size_t) p.size + 8, 0);
        input_->setPosition(p.offset);
        if (input_->read(raw_.data(), p.size) != p.size) return false;
        if (!(stream_.alac ? alac_->decode(raw_.data(), p.size, pcm_) : decodeAac(p.size))) return false;
        decoded_ = (juce::int64) packet;
        return true;
    }

    bool decodeAac(int size)
    {
        if (!aacInitialised_) {
            unsigned long rate = 0;
            unsigned char ch = 0;
            if (NeAACDecInit(aac_, raw_.data(), (unsigned long) size, &rate, &ch) < 0) return false;
            keepFirstPacket();
        }
        NeAACDecFrameInfo info = {};
        const auto* out = static_cast<const float*>(NeAACDecDecode(aac_, &info, raw_.data(), (unsigned long) size));
        if (info.error != 0 || out == nullptr || info.channels == 0 || info.samples == 0) return false;
        sampleRate = (double) info.samplerate;
        numChannels = (unsigned int) info.channels;
        framesPerPacket_ = (int) (info.samples / info.channels);
        pcm_.assign(out, out + info.samples);
        return true;
    }

    std::unique_ptr<juce::FileInputStream> input_;
    Stream stream_;
    std::unique_ptr<AlacPacketDecoder> alac_;
    NeAACDecHandle aac_ = nullptr;
    bool aacInitialised_ = false;
    std::vector<juce::uint8> raw_;
    std::vector<float> pcm_;
    juce::int64 decoded_ = -2;
    int framesPerPacket_ = 0;
    bool adts_ = false;
};

} // namespace

std::unique_ptr<juce::AudioFormatReader> openMp4(const juce::File& file)
{
    auto reader = std::make_unique<Mp4Reader>();
    if (!reader->initialise(file)) return nullptr;
    return reader;
}

} // namespace duplicity
