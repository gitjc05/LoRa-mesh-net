#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace mesh_comm {

struct GeolocationMessage {
    std::uint8_t track_id{};
    std::uint8_t type{};
    std::uint8_t prediction_code{};
    float longitude{};
    float latitude{};
    float hae{};
};

inline constexpr std::size_t geolocation_payload_size = 17;

std::array<std::uint8_t, geolocation_payload_size> encode_geolocation(
    const GeolocationMessage& message);

std::optional<GeolocationMessage> decode_geolocation(
    std::span<const std::uint8_t> payload);

}  // namespace mesh_comm
