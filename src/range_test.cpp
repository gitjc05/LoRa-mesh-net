#include "mesh_comm/mesh_comm.hpp"
#include "mesh_comm/protocol.hpp"

#include <chrono>
#include <csignal>
#include <iostream>
#include <string>
#include <thread>

namespace {

volatile std::sig_atomic_t keep_running = 1;

void handle_interrupt(int) {
    keep_running = 0;
}

std::string select_serial_device(const std::string& offered_default) {
#ifdef _WIN32
    std::cout << "COM port [" << offered_default << "]: " << std::flush;
#else
    std::cout << "Serial device [" << offered_default << "]: " << std::flush;
#endif

    std::string selected_device;
    if (!std::getline(std::cin, selected_device)) {
        return "/quit";
    }
    if (selected_device.empty()) {
        return offered_default;
    }
    return selected_device;
}

}  // namespace

int main(int argc, char** argv) {
    std::signal(SIGINT, handle_interrupt);
    std::cout << std::unitbuf;

    mesh_comm::SerialConfig config;
    if (argc > 1) {
        config.device = argv[1];
    }

    mesh_comm::MeshComm client;
    while (true) {
        config.device = select_serial_device(config.device);
        if (config.device == "/quit") {
            return 0;
        }
        if (client.connect(config)) {
            break;
        }
        std::cerr << "Could not connect to " << config.device << ": " << client.last_error() << '\n';
        std::cerr << "Select another serial device or enter /quit.\n";
    }

    client.select_channel(mesh_comm::protocol::private_channel_index);
    std::cout << "Mesh range-test responder connected to " << config.device << '\n'
              << "Listening for GeoChat on private ch1. Press Ctrl+C to stop.\n";

    while (keep_running && client.is_connected()) {
        for (const auto& message : client.poll_received()) {
            if (message.type != mesh_comm::ReceivedMessageType::geo_chat ||
                message.channel != mesh_comm::protocol::private_channel_index) {
                continue;
            }

            std::cout << "[private ch1 from 0x" << std::hex << message.from << std::dec
                      << "] " << message.text << '\n';

            // Suppress responder-to-responder feedback loops during field use.
            if (message.text.rfind("ACK ", 0) == 0) {
                continue;
            }

            const auto response = "ACK " + message.text;
            if (client.send_geo_chat(response)) {
                std::cout << "[private ch1 sent] " << response << '\n';
            } else {
                std::cerr << "Could not send response: " << client.last_error() << '\n';
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{50});
    }

    if (!client.is_connected()) {
        std::cerr << "Connection lost: " << client.last_error() << '\n';
    }
    client.disconnect();
    return 0;
}
