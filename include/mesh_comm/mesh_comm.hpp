#pragma once

#include "mesh_comm/geolocation.hpp"

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace mesh_comm {

// Host-side serial settings for a USB-connected Meshtastic radio.
struct SerialConfig {
#ifdef _WIN32
    std::string device{"COM4"};
#else
    std::string device{"/dev/ttyACM0"};
#endif
    std::uint32_t baud_rate{115200};
};

enum class ReceivedMessageType {
    geo_chat,
    geolocation
};

// Normalized application message returned by poll_received(). The sender is a
// Meshtastic node number and channel is the logical Meshtastic channel index.
struct ReceivedMessage {
    ReceivedMessageType type{};
    std::uint32_t from{};
    std::uint32_t channel{};
    std::string text;
    GeolocationMessage geolocation;
};

// Native C++ client for the subset of the Meshtastic USB serial API required by
// this project. A connected client owns a background reader thread; callers
// send from their own thread and drain received messages with poll_received().
class MeshComm {
public:
    MeshComm();
    ~MeshComm();

    MeshComm(const MeshComm&) = delete;
    MeshComm& operator=(const MeshComm&) = delete;
    MeshComm(MeshComm&&) noexcept;
    MeshComm& operator=(MeshComm&&) noexcept;

    // Opens the serial device, starts the reader thread, and requests the
    // initial radio configuration stream.
    bool connect(const SerialConfig& config = {});
    void disconnect();
    bool is_connected() const;

    // Sends application messages as LoRa broadcasts on active_channel().
    bool send_geo_chat(const std::string& text);
    bool send_geolocation(const GeolocationMessage& message);

    // Selects the logical Meshtastic channel used by subsequent sends. Channel
    // 0 is the public primary channel; channel 1 is the provisioned private
    // mesh-net group channel.
    bool select_channel(std::uint32_t channel_index);
    std::uint32_t active_channel() const;

    // Drains queued messages without waiting for additional radio traffic.
    std::vector<ReceivedMessage> poll_received();

    // Returns the most recent serial or protocol error.
    std::string last_error() const;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace mesh_comm
