#pragma once

#include "mesh_comm/geolocation.hpp"

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace mesh_comm {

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

struct ReceivedMessage {
    ReceivedMessageType type{};
    std::uint32_t from{};
    std::uint32_t channel{};
    std::string text;
    GeolocationMessage geolocation;
};

class MeshComm {
public:
    MeshComm();
    ~MeshComm();

    MeshComm(const MeshComm&) = delete;
    MeshComm& operator=(const MeshComm&) = delete;
    MeshComm(MeshComm&&) noexcept;
    MeshComm& operator=(MeshComm&&) noexcept;

    bool connect(const SerialConfig& config = {});
    void disconnect();
    bool is_connected() const;

    bool send_geo_chat(const std::string& text);
    bool send_geolocation(const GeolocationMessage& message);
    bool select_channel(std::uint32_t channel_index);
    std::uint32_t active_channel() const;
    std::vector<ReceivedMessage> poll_received();

    std::string last_error() const;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace mesh_comm
