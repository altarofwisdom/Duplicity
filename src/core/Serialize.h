#pragma once
#include "core/Types.h"
#include <optional>

namespace duplicity {

constexpr std::uint32_t kFormatVersion = 3;   // bump when features change: caches are recomputed

std::vector<std::uint8_t> serialize(const Track& track);
std::optional<Track> deserialize(const void* data, size_t size);

} // namespace duplicity
