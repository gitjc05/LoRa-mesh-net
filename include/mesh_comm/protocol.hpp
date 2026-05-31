#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mesh_comm::protocol {

using Bytes = std::vector<std::uint8_t>;

inline constexpr std::uint8_t frame_start_1 = 0x94;
inline constexpr std::uint8_t frame_start_2 = 0xC3;
inline constexpr std::size_t maximum_radio_payload_size = 512;
inline constexpr std::size_t maximum_data_payload_size = 233;
inline constexpr std::uint32_t broadcast_node = 0xFFFFFFFF;
inline constexpr std::uint32_t text_message_app = 1;
inline constexpr std::uint32_t private_app = 256;
inline constexpr std::uint32_t default_hop_limit = 3;
inline constexpr std::uint32_t reliable_priority = 70;
inline constexpr std::uint32_t public_channel_index = 0;
inline constexpr std::uint32_t private_channel_index = 1;
inline constexpr std::uint32_t maximum_channel_index = 7;

struct ReceivedPacket {
    std::uint32_t from{};
    std::uint32_t to{};
    std::uint32_t channel{};
    std::uint32_t id{};
    std::uint32_t port_num{};
    Bytes payload;
};

Bytes encode_to_radio_packet(
    std::uint32_t port_num,
    std::span<const std::uint8_t> payload,
    std::uint32_t destination = broadcast_node,
    std::uint32_t packet_id = 1,
    std::uint32_t hop_limit = default_hop_limit,
    std::uint32_t priority = reliable_priority,
    std::uint32_t channel_index = public_channel_index);

Bytes encode_want_config(std::uint32_t nonce);
Bytes encode_heartbeat(std::uint32_t nonce);
Bytes encode_disconnect();
Bytes make_serial_frame(std::span<const std::uint8_t> protobuf_payload);

std::optional<ReceivedPacket> decode_from_radio(
    std::span<const std::uint8_t> protobuf_payload);
std::optional<std::uint32_t> decode_config_complete_id(
    std::span<const std::uint8_t> protobuf_payload);

class SerialFrameDecoder {
public:
    std::vector<Bytes> consume(std::span<const std::uint8_t> bytes);

private:
    enum class State {
        wait_start_1,
        wait_start_2,
        length_high,
        length_low,
        payload
    };

    void reset();

    State state_{State::wait_start_1};
    std::size_t expected_size_{};
    Bytes payload_;
};

}  // namespace mesh_comm::protocol
