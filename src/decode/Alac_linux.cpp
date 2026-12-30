#include "decode/Alac_linux.h"
#include <ALACBitUtilities.h>
#include <ALACDecoder.h>

namespace duplicity {

struct AlacPacketDecoder::Impl { ALACDecoder decoder; };

AlacPacketDecoder::AlacPacketDecoder() : impl_(std::make_unique<Impl>()) {}
AlacPacketDecoder::~AlacPacketDecoder() = default;

bool AlacPacketDecoder::open(std::vector<std::uint8_t>& cookie)
{
    if (impl_->decoder.Init(cookie.data(), static_cast<uint32_t>(cookie.size())) != 0) return false;
    const auto& config = impl_->decoder.mConfig;
    sampleRate = static_cast<int>(config.sampleRate);
    channels = config.numChannels;
    bitDepth = config.bitDepth;
    framesPerPacket = static_cast<int>(config.frameLength);
    return channels >= 1 && channels <= 8 && framesPerPacket > 0 && framesPerPacket <= 65536;
}

bool AlacPacketDecoder::decode(std::uint8_t* packet, int size, std::vector<float>& pcm)
{
    const int bytes = bitDepth == 16 ? 2 : bitDepth == 32 ? 4 : 3;
    std::vector<std::uint8_t> out(static_cast<size_t>(framesPerPacket) * static_cast<size_t>(channels) * 4);
    BitBuffer bits;
    BitBufferInit(&bits, packet, static_cast<uint32_t>(size));
    uint32_t frames = 0;
    if (impl_->decoder.Decode(&bits, out.data(), static_cast<uint32_t>(framesPerPacket), static_cast<uint32_t>(channels), &frames) != 0)
        return false;
    pcm.resize(static_cast<size_t>(frames) * static_cast<size_t>(channels));
    const float scale = 1.0f / static_cast<float>(1u << (bytes * 8 - 1));
    for (size_t i = 0; i < pcm.size(); ++i) {
        const auto* b = out.data() + i * static_cast<size_t>(bytes);
        std::uint32_t value = 0;
        for (int k = 0; k < bytes; ++k) value |= static_cast<std::uint32_t>(b[k]) << (8 * k);
        const int shift = 32 - bytes * 8;
        pcm[i] = static_cast<float>(static_cast<std::int32_t>(value << shift) >> shift) * scale;
    }
    return true;
}

} // namespace duplicity
