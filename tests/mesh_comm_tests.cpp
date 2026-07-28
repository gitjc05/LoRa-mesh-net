#include "mesh_comm/geolocation.hpp"
#include "mesh_comm/protocol.hpp"
#include "mesh_comm/tak_cot.hpp"

#include <array>
#include <bit>
#include <cstdint>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

int failures = 0;

void expect(bool condition, const std::string& description) {
    if (!condition) {
        std::cerr << "FAILED: " << description << '\n';
        ++failures;
    }
}

void append_varint(std::vector<std::uint8_t>& bytes, std::uint64_t value) {
    do {
        auto byte = static_cast<std::uint8_t>(value & 0x7F);
        value >>= 7;
        if (value != 0) {
            byte |= 0x80;
        }
        bytes.push_back(byte);
    } while (value != 0);
}

void append_bytes(
    std::vector<std::uint8_t>& bytes,
    std::uint8_t key,
    std::span<const std::uint8_t> value) {
    bytes.push_back(key);
    append_varint(bytes, value.size());
    bytes.insert(bytes.end(), value.begin(), value.end());
}

void append_fixed_32(std::vector<std::uint8_t>& bytes, std::uint8_t key, std::uint32_t value) {
    bytes.push_back(key);
    for (std::size_t index = 0; index < 4; ++index) {
        bytes.push_back(static_cast<std::uint8_t>(value >> (index * 8)));
    }
}

void test_geolocation_codec() {
    const mesh_comm::GeolocationMessage input{7, 2, true, 9, -77.0365F, 38.8977F, 14.25F};
    const auto bytes = mesh_comm::encode_geolocation(input);

    expect(bytes.size() == 17, "Geolocation message is 17 bytes");
    expect(bytes[0] == 7 && bytes[1] == 2 && bytes[2] == 0x89, "Geolocation prefix fields");
    expect(bytes[11] == 0 && bytes[12] == 0, "Reserved ICD bytes are zero-filled");

    const auto decoded = mesh_comm::decode_geolocation(bytes);
    expect(decoded.has_value(), "Geolocation payload decodes");
    expect(decoded && decoded->tak_forward, "TAK forwarding flag round trips");
    expect(decoded && decoded->prediction_code == 9, "Prediction code uses low seven bits");
    expect(decoded && std::bit_cast<std::uint32_t>(decoded->longitude) ==
                          std::bit_cast<std::uint32_t>(input.longitude),
           "Longitude round trips");
    expect(decoded && std::bit_cast<std::uint32_t>(decoded->latitude) ==
                          std::bit_cast<std::uint32_t>(input.latitude),
           "Latitude round trips");
    expect(decoded && std::bit_cast<std::uint32_t>(decoded->hae) ==
                          std::bit_cast<std::uint32_t>(input.hae),
           "HAE round trips");

    const std::array<std::uint8_t, mesh_comm::geolocation_payload_size> max_prediction{
        1, 2, 0x7F, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };
    const auto max_prediction_decoded = mesh_comm::decode_geolocation(max_prediction);
    expect(max_prediction_decoded && !max_prediction_decoded->tak_forward,
           "Clear MSB disables TAK forwarding");
    expect(max_prediction_decoded && max_prediction_decoded->prediction_code == 127,
           "Prediction code supports values 0 through 127");
}

void test_text_encoding() {
    const std::array<std::uint8_t, 2> text{'h', 'i'};
    const auto bytes = mesh_comm::protocol::encode_to_radio_packet(
        mesh_comm::protocol::text_message_app,
        text,
        mesh_comm::protocol::broadcast_node,
        0x12345678);
    const std::vector<std::uint8_t> expected{
        0x0A, 0x16,
        0x15, 0xFF, 0xFF, 0xFF, 0xFF,
        0x22, 0x06,
        0x08, 0x01,
        0x12, 0x02, 'h', 'i',
        0x35, 0x78, 0x56, 0x34, 0x12,
        0x48, 0x03,
        0x58, 0x46
    };
    expect(bytes == expected, "Text ToRadio protobuf matches official SDK output fields");

    const auto private_bytes = mesh_comm::protocol::encode_to_radio_packet(
        mesh_comm::protocol::text_message_app,
        text,
        mesh_comm::protocol::broadcast_node,
        0x12345678,
        mesh_comm::protocol::default_hop_limit,
        mesh_comm::protocol::reliable_priority,
        mesh_comm::protocol::private_channel_index);
    const std::vector<std::uint8_t> expected_private{
        0x0A, 0x18,
        0x15, 0xFF, 0xFF, 0xFF, 0xFF,
        0x18, 0x01,
        0x22, 0x06,
        0x08, 0x01,
        0x12, 0x02, 'h', 'i',
        0x35, 0x78, 0x56, 0x34, 0x12,
        0x48, 0x03,
        0x58, 0x46
    };
    expect(private_bytes == expected_private, "Private sends select Meshtastic channel index 1");

    bool rejected_oversized_payload = false;
    try {
        const std::array<std::uint8_t, mesh_comm::protocol::maximum_data_payload_size + 1>
            oversized{};
        mesh_comm::protocol::encode_to_radio_packet(
            mesh_comm::protocol::text_message_app, oversized);
    } catch (const std::length_error&) {
        rejected_oversized_payload = true;
    }
    expect(rejected_oversized_payload, "Oversized LoRa application payload is rejected");
}

void test_receive_and_framing() {
    std::vector<std::uint8_t> data{0x08};
    append_varint(data, mesh_comm::protocol::private_app);
    const std::array<std::uint8_t, 3> custom_payload{4, 5, 6};
    append_bytes(data, 0x12, custom_payload);

    std::vector<std::uint8_t> mesh_packet;
    append_fixed_32(mesh_packet, 0x0D, 0x01020304);
    append_fixed_32(mesh_packet, 0x15, mesh_comm::protocol::broadcast_node);
    append_bytes(mesh_packet, 0x22, data);

    std::vector<std::uint8_t> from_radio{0x08, 0x07};
    append_bytes(from_radio, 0x12, mesh_packet);
    const auto frame = mesh_comm::protocol::make_serial_frame(from_radio);

    mesh_comm::protocol::SerialFrameDecoder decoder;
    const std::array<std::uint8_t, 4> noise{'l', 'o', 'g', '\n'};
    expect(decoder.consume(noise).empty(), "Serial decoder ignores log output");
    expect(decoder.consume(std::span<const std::uint8_t>{frame.data(), 3}).empty(),
           "Serial decoder waits for a complete frame");
    const auto frames =
        decoder.consume(std::span<const std::uint8_t>{frame.data() + 3, frame.size() - 3});
    expect(frames.size() == 1, "Serial decoder emits a segmented frame");

    const auto packet = frames.empty()
                            ? std::optional<mesh_comm::protocol::ReceivedPacket>{}
                            : mesh_comm::protocol::decode_from_radio(frames.front());
    expect(packet.has_value(), "FromRadio protobuf decodes");
    expect(packet && packet->from == 0x01020304, "FromRadio sender decodes");
    expect(packet && packet->port_num == mesh_comm::protocol::private_app,
           "FromRadio private port decodes");
    expect(packet && packet->payload ==
                         std::vector<std::uint8_t>(custom_payload.begin(), custom_payload.end()),
           "FromRadio custom payload decodes");
}

void test_configuration_handshake() {
    const auto heartbeat = mesh_comm::protocol::encode_heartbeat(0);
    expect(heartbeat == std::vector<std::uint8_t>{0x3A, 0x00},
           "Empty heartbeat matches official SDK output");

    const std::vector<std::uint8_t> config_complete{
        0x3D, 0x2C, 0x0F, 0x01, 0x00
    };
    const auto config_id = mesh_comm::protocol::decode_config_complete_id(config_complete);
    expect(config_id && *config_id == 69420, "Configuration completion ID decodes");
}

void test_tak_cot_conversion() {
    const mesh_comm::GeolocationMessage message{7, 1, true, 9, -77.0365F, 38.8977F, 14.25F};
    const auto cot = mesh_comm::make_tak_cot(message, 0xAC9880F5);

    expect(cot.find("<event version=\"2.0\"") != std::string::npos,
           "TAK CoT event is generated");
    expect(cot.find("uid=\"mesh-ac9880f5-track-7\"") != std::string::npos,
           "TAK CoT UID includes sender and track ID");
    expect(cot.find("type=\"a-f-G-U-C\"") != std::string::npos,
           "TAK CoT type maps track type");
    expect(cot.find("lat=\"38.8977013\"") != std::string::npos,
           "TAK CoT latitude maps from ICD latitude");
    expect(cot.find("lon=\"-77.0364990\"") != std::string::npos,
           "TAK CoT longitude maps from ICD longitude");
    expect(cot.find("hae=\"14.2500000\"") != std::string::npos,
           "TAK CoT HAE maps from ICD HAE");
}

void test_official_sdk_receive_vector() {
    const std::vector<std::uint8_t> from_radio{
        0x12, 0x3F,
        0x0D, 0xF5, 0x80, 0x98, 0xAC,
        0x15, 0xFF, 0xFF, 0xFF, 0xFF,
        0x22, 0x13,
        0x08, 0x01,
        0x12, 0x0D, 'p', 'y', 't', 'h', 'o', 'n', '-', 't', 'o', '-', 'c', 'p', 'p',
        0x48, 0x00,
        0x35, 0x78, 0x56, 0x34, 0x12,
        0x45, 0x00, 0x00, 0x24, 0x41,
        0x48, 0x03,
        0x60, 0xF2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x01,
        0x78, 0x03,
        0x98, 0x01, 0xF5, 0x01,
        0xA8, 0x01, 0x01
    };

    const auto packet = mesh_comm::protocol::decode_from_radio(from_radio);
    expect(packet.has_value(), "Official SDK-shaped FromRadio protobuf decodes");
    expect(packet && packet->from == 0xAC9880F5, "Official SDK-shaped sender decodes");
    expect(packet && packet->port_num == mesh_comm::protocol::text_message_app,
           "Official SDK-shaped text port decodes");
    expect(packet && packet->payload ==
                         std::vector<std::uint8_t>{'p', 'y', 't', 'h', 'o', 'n', '-',
                                                   't', 'o', '-', 'c', 'p', 'p'},
           "Official SDK-shaped text payload decodes");
}

}  // namespace

int main() {
    test_geolocation_codec();
    test_text_encoding();
    test_receive_and_framing();
    test_configuration_handshake();
    test_tak_cot_conversion();
    test_official_sdk_receive_vector();

    if (failures != 0) {
        std::cerr << failures << " test(s) failed\n";
        return 1;
    }
    std::cout << "All mesh_comm tests passed\n";
    return 0;
}
