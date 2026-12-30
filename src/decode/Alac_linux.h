#pragma once
#include <cstdint>
#include <memory>
#include <vector>

namespace duplicity {

/* Apple's ALAC decoder behind its own header to avoid symbol clashes. */
class AlacPacketDecoder {
public:
    AlacPacketDecoder();
    ~AlacPacketDecoder();

    bool open(std::vector<std::uint8_t>& cookie);
    /* `packet` must have a few spare bytes after `size`. Fills interleaved floats. */
    bool decode(std::uint8_t* packet, int size, std::vector<float>& pcm);

    int sampleRate = 0, channels = 0, bitDepth = 0, framesPerPacket = 0;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace duplicity
