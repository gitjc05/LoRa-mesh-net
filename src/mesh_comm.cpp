#include "mesh_comm/mesh_comm.hpp"

#include "mesh_comm/protocol.hpp"
#include "serial_port.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <mutex>
#include <random>
#include <span>
#include <thread>
#include <utility>

namespace mesh_comm {
namespace {

// Correlates the initial want_config request with the radio's completion frame.
constexpr std::uint32_t config_nonce = 69420;

bool debug_enabled() {
    static const bool enabled = std::getenv("MESH_COMM_DEBUG") != nullptr;
    return enabled;
}

void debug_log(const std::string& message) {
    if (debug_enabled()) {
        std::cerr << "[mesh_comm] " << message << '\n';
    }
}

}  // namespace

class MeshComm::Impl {
public:
    ~Impl() {
        disconnect();
    }

    bool connect(const SerialConfig& config) {
        disconnect();
        try {
            serial_.open(config);
            running_ = true;
            // Meshtastic's serial API recommends wake bytes before the first
            // framed protobuf message so a sleeping parser can synchronize.
            std::array<std::uint8_t, 32> wake_bytes{};
            wake_bytes.fill(protocol::frame_start_2);
            write_bytes(wake_bytes);
            std::this_thread::sleep_for(std::chrono::milliseconds{100});
            reader_thread_ = std::thread{[this] { reader_loop(); }};
            send_protobuf(protocol::encode_want_config(config_nonce));
            debug_log("sent configuration request");
            return true;
        } catch (const std::exception& exception) {
            set_error(exception.what());
            running_ = false;
            serial_.close();
            if (reader_thread_.joinable()) {
                reader_thread_.join();
            }
            return false;
        }
    }

    void disconnect() {
        if (!serial_.is_open() && !reader_thread_.joinable()) {
            return;
        }
        if (running_) {
            try {
                send_protobuf(protocol::encode_disconnect());
            } catch (...) {
            }
        }
        running_ = false;
        serial_.close();
        if (reader_thread_.joinable()) {
            reader_thread_.join();
        }
    }

    bool is_connected() const {
        return running_ && serial_.is_open();
    }

    bool send(std::uint32_t port_num, std::span<const std::uint8_t> payload) {
        try {
            // Packets are group broadcasts. The radio chooses the configured
            // PSK for channel_index_ and encrypts before transmitting over RF.
            send_protobuf(protocol::encode_to_radio_packet(
                port_num,
                payload,
                protocol::broadcast_node,
                next_packet_id(),
                protocol::default_hop_limit,
                protocol::reliable_priority,
                channel_index_));
            return true;
        } catch (const std::exception& exception) {
            set_error(exception.what());
            return false;
        }
    }

    std::vector<ReceivedMessage> poll_received() {
        // Move the entire queue to the caller quickly so serial processing is
        // never held up by console rendering or application work.
        std::lock_guard lock{queue_mutex_};
        std::vector<ReceivedMessage> messages;
        messages.reserve(received_.size());
        while (!received_.empty()) {
            messages.push_back(std::move(received_.front()));
            received_.pop_front();
        }
        return messages;
    }

    bool select_channel(std::uint32_t channel_index) {
        if (channel_index > protocol::maximum_channel_index) {
            set_error("Meshtastic channel index must be between 0 and 7");
            return false;
        }
        channel_index_ = channel_index;
        return true;
    }

    std::uint32_t active_channel() const {
        return channel_index_;
    }

    std::string last_error() const {
        std::lock_guard lock{error_mutex_};
        return last_error_;
    }

private:
    std::uint32_t next_packet_id() {
        auto id = ++packet_id_;
        if (id == 0) {
            id = ++packet_id_;
        }
        return id;
    }

    void reader_loop() {
        std::array<std::uint8_t, 256> input{};
        auto last_heartbeat = std::chrono::steady_clock::now();

        try {
            while (running_) {
                const auto count = serial_.read(input);
                if (count != 0) {
                    for (const auto& frame :
                         decoder_.consume(std::span<const std::uint8_t>{input.data(), count})) {
                        handle_frame(frame);
                    }
                }

                const auto now = std::chrono::steady_clock::now();
                if (now - last_heartbeat >= std::chrono::seconds{60}) {
                    // Keep the host API session alive during idle periods.
                    send_protobuf(protocol::encode_heartbeat(++heartbeat_nonce_));
                    debug_log("sent periodic heartbeat");
                    last_heartbeat = now;
                }
            }
        } catch (const std::exception& exception) {
            if (running_) {
                set_error(exception.what());
            }
        }
        running_ = false;
    }

    void handle_frame(std::span<const std::uint8_t> frame) {
        debug_log("received serial frame bytes=" + std::to_string(frame.size()));
        const auto packet = protocol::decode_from_radio(frame);
        if (!packet) {
            const auto completed_config = protocol::decode_config_complete_id(frame);
            if (completed_config && *completed_config == config_nonce) {
                // Match the SDK behavior: acknowledge the completed startup
                // configuration stream with an immediate empty heartbeat.
                send_protobuf(protocol::encode_heartbeat(0));
                debug_log("configuration complete; sent initial heartbeat");
            }
            return;
        }

        debug_log("received mesh packet port=" + std::to_string(packet->port_num) +
                  " channel=" + std::to_string(packet->channel) +
                  " payload_bytes=" + std::to_string(packet->payload.size()));
        if (packet->port_num == protocol::text_message_app) {
            ReceivedMessage message;
            message.type = ReceivedMessageType::geo_chat;
            message.from = packet->from;
            message.channel = packet->channel;
            message.text.assign(packet->payload.begin(), packet->payload.end());
            push_received(std::move(message));
        } else if (packet->port_num == protocol::private_app) {
            const auto geolocation = decode_geolocation(packet->payload);
            if (geolocation) {
                ReceivedMessage message;
                message.type = ReceivedMessageType::geolocation;
                message.from = packet->from;
                message.channel = packet->channel;
                message.geolocation = *geolocation;
                push_received(std::move(message));
            }
        }
    }

    void push_received(ReceivedMessage message) {
        std::lock_guard lock{queue_mutex_};
        received_.push_back(std::move(message));
    }

    void send_protobuf(std::span<const std::uint8_t> protobuf_payload) {
        write_bytes(protocol::make_serial_frame(protobuf_payload));
    }

    void write_bytes(std::span<const std::uint8_t> bytes) {
        // User sends and reader-thread heartbeats share one serial transport.
        std::lock_guard lock{write_mutex_};
        serial_.write(bytes);
    }

    void set_error(std::string message) {
        std::lock_guard lock{error_mutex_};
        last_error_ = std::move(message);
    }

    SerialPort serial_;
    protocol::SerialFrameDecoder decoder_;
    std::atomic<bool> running_{false};
    std::thread reader_thread_;
    std::mutex write_mutex_;
    std::mutex queue_mutex_;
    std::deque<ReceivedMessage> received_;
    mutable std::mutex error_mutex_;
    std::string last_error_;
    std::uint32_t heartbeat_nonce_{};
    std::atomic<std::uint32_t> packet_id_{std::random_device{}()};
    std::atomic<std::uint32_t> channel_index_{protocol::private_channel_index};
};

MeshComm::MeshComm() : impl_{std::make_unique<Impl>()} {}

MeshComm::~MeshComm() = default;

MeshComm::MeshComm(MeshComm&&) noexcept = default;

MeshComm& MeshComm::operator=(MeshComm&&) noexcept = default;

bool MeshComm::connect(const SerialConfig& config) {
    return impl_->connect(config);
}

void MeshComm::disconnect() {
    impl_->disconnect();
}

bool MeshComm::is_connected() const {
    return impl_->is_connected();
}

bool MeshComm::send_geo_chat(const std::string& text) {
    return impl_->send(
        protocol::text_message_app,
        std::span<const std::uint8_t>{
            reinterpret_cast<const std::uint8_t*>(text.data()),
            text.size()});
}

bool MeshComm::send_geolocation(const GeolocationMessage& message) {
    const auto payload = encode_geolocation(message);
    return impl_->send(protocol::private_app, payload);
}

bool MeshComm::select_channel(std::uint32_t channel_index) {
    return impl_->select_channel(channel_index);
}

std::uint32_t MeshComm::active_channel() const {
    return impl_->active_channel();
}

std::vector<ReceivedMessage> MeshComm::poll_received() {
    return impl_->poll_received();
}

std::string MeshComm::last_error() const {
    return impl_->last_error();
}

}  // namespace mesh_comm
