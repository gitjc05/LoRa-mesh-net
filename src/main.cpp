#include "mesh_comm/mesh_comm.hpp"
#include "mesh_comm/protocol.hpp"
#include "mesh_comm/tak_cot.hpp"
#include "mesh_comm/tak_udp_sender.hpp"

#include <atomic>
#include <chrono>
#include <cctype>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

namespace {

// Input and the asynchronous receiver both render to the same console.
std::mutex console_mutex;

std::string trim_copy(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return {};
    }
    const auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

std::string lower_ascii(std::string text) {
    for (auto& character : text) {
        character = static_cast<char>(
            std::tolower(static_cast<unsigned char>(character)));
    }
    return text;
}

std::string channel_label(std::uint32_t channel) {
    if (channel == mesh_comm::protocol::private_channel_index) {
        return "private ch1";
    }
    if (channel == mesh_comm::protocol::public_channel_index) {
        return "public ch0";
    }
    return "ch" + std::to_string(channel);
}

void print_prompt(const mesh_comm::MeshComm& client) {
    std::cout << '[' << channel_label(client.active_channel()) << "] > " << std::flush;
}

void print_received(
    const mesh_comm::MeshComm& client,
    const mesh_comm::ReceivedMessage& message) {
    std::lock_guard lock{console_mutex};
    std::cout << '\n';
    if (message.type == mesh_comm::ReceivedMessageType::geo_chat) {
        std::cout << "[GeoChat " << channel_label(message.channel) << " from 0x"
                  << std::hex << std::setw(8) << std::setfill('0')
                  << message.from << std::dec << "] " << message.text << '\n';
    } else {
        const auto& geo = message.geolocation;
        std::cout << "[Geolocation " << channel_label(message.channel) << " from 0x"
                  << std::hex << std::setw(8) << std::setfill('0')
                  << message.from << std::dec << "]"
                  << " tId=" << static_cast<unsigned>(geo.track_id)
                  << " type=" << static_cast<unsigned>(geo.type)
                  << " pred=" << static_cast<unsigned>(geo.prediction_code)
                  << " takForward=" << (geo.tak_forward ? "true" : "false")
                  << " lon=" << geo.longitude
                  << " lat=" << geo.latitude
                  << " hae=" << geo.hae << '\n';
    }
    print_prompt(client);
}

void forward_tak_if_requested(
    const mesh_comm::MeshComm& client,
    const mesh_comm::ReceivedMessage& message) {
    if (message.type != mesh_comm::ReceivedMessageType::geolocation ||
        !message.geolocation.tak_forward) {
        return;
    }

    const auto cot = mesh_comm::make_tak_cot(message.geolocation, message.from);
    std::string error;
    const auto sent = mesh_comm::send_tak_cot_udp(cot, error);

    std::lock_guard lock{console_mutex};
    if (sent) {
        std::cout << "\n[TAK CoT forwarded to 127.0.0.1:4242 UDP]\n";
    } else {
        std::cerr << "\nTAK CoT forward failed: " << error << '\n';
    }
    print_prompt(client);
}

bool try_send_geo_command(mesh_comm::MeshComm& client, const std::string& line) {
    std::istringstream input{line};
    std::string command;
    unsigned track_id = 0;
    unsigned type = 0;
    unsigned prediction = 0;
    unsigned tak_forward = 0;
    std::string trailing;
    mesh_comm::GeolocationMessage message;
    input >> command >> track_id >> type >> prediction
          >> message.longitude >> message.latitude >> message.hae;
    if (!input) {
        std::lock_guard lock{console_mutex};
        std::cout << "Usage: /geo <tId> <type> <pred 0-127> <lon> <lat> <hae> [takForward 0|1]\n";
        return false;
    }
    if (!(input >> tak_forward)) {
        input.clear();
    }
    if ((input >> trailing) || track_id > 255 || type > 255 || prediction > 127 ||
        tak_forward > 1) {
        std::lock_guard lock{console_mutex};
        std::cout << "Usage: /geo <tId> <type> <pred 0-127> <lon> <lat> <hae> [takForward 0|1]\n";
        return false;
    }

    message.track_id = static_cast<std::uint8_t>(track_id);
    message.type = static_cast<std::uint8_t>(type);
    message.tak_forward = tak_forward != 0;
    message.prediction_code = static_cast<std::uint8_t>(prediction);
    return client.send_geolocation(message);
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

    std::cout << "Mesh Comm connected to " << config.device << '\n'
              << "Active channel: private ch1 (encrypted group channel).\n"
              << "Enter GeoChat text, /public, /private, "
                 "/geo <tId> <type> <pred> <lon> <lat> <hae> [takForward 0|1], or /quit.\n";

    std::atomic<bool> keep_running{true};
    // Console input remains blocking and simple. This polling thread drains
    // radio messages independently so incoming traffic appears promptly.
    std::thread receiver{[&] {
        bool connection_loss_reported = false;
        while (keep_running) {
            for (const auto& message : client.poll_received()) {
                print_received(client, message);
                forward_tak_if_requested(client, message);
            }
            if (!client.is_connected() && !connection_loss_reported) {
                std::lock_guard lock{console_mutex};
                std::cerr << "\nConnection lost: " << client.last_error() << '\n';
                print_prompt(client);
                connection_loss_reported = true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{50});
        }
    }};

    std::string line;
    while (keep_running) {
        {
            std::lock_guard lock{console_mutex};
            print_prompt(client);
        }
        if (!std::getline(std::cin, line)) {
            keep_running = false;
            break;
        }

        const auto command = lower_ascii(trim_copy(line));
        if (command == "/quit") {
            keep_running = false;
            break;
        }

        bool sent = false;
        if (command == "/public") {
            sent = client.select_channel(mesh_comm::protocol::public_channel_index);
            std::lock_guard lock{console_mutex};
            std::cout << "Active channel: public ch0 (default public Meshtastic channel).\n";
        } else if (command == "/private") {
            sent = client.select_channel(mesh_comm::protocol::private_channel_index);
            std::lock_guard lock{console_mutex};
            std::cout << "Active channel: private ch1 (encrypted group channel).\n";
        } else if (command.rfind("/geo", 0) == 0) {
            sent = try_send_geo_command(client, line);
        } else if (!command.empty()) {
            sent = client.send_geo_chat(line);
        }

        if (!sent && !command.empty()) {
            std::lock_guard lock{console_mutex};
            std::cerr << "Send failed: " << client.last_error() << '\n';
        }
    }

    keep_running = false;
    receiver.join();
    client.disconnect();
    return 0;
}
