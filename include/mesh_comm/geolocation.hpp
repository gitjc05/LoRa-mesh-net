#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace mesh_comm {

// Application payload defined by ICD.md. The wire codec preserves the ICD's
// little-endian float representation and its two reserved bytes.
struct GeolocationMessage {
    std::uint8_t track_id{};
    std::uint8_t type{};
    bool tak_forward{};
    std::uint8_t prediction_code{};
    float longitude{};
    float latitude{};
    float hae{};
};

inline constexpr std::size_t geolocation_payload_size = 17;

// Encodes the fixed-width ICD payload. Bytes 11 and 12 remain zero-filled.
std::array<std::uint8_t, geolocation_payload_size> encode_geolocation(
    const GeolocationMessage& message);

// Rejects payloads whose size does not exactly match the ICD.
std::optional<GeolocationMessage> decode_geolocation(
    std::span<const std::uint8_t> payload);

}  // namespace mesh_comm
