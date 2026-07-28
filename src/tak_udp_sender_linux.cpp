#include "mesh_comm/tak_udp_sender.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <sys/socket.h>
#include <unistd.h>

namespace mesh_comm {

bool send_tak_cot_udp(std::string_view cot_xml, std::string& error) {
    const auto socket_handle = socket(AF_INET, SOCK_DGRAM, 0);
    if (socket_handle < 0) {
        error = std::string{"UDP socket creation failed: "} + std::strerror(errno);
        return false;
    }

    sockaddr_in destination{};
    destination.sin_family = AF_INET;
    destination.sin_port = htons(4242);
    inet_pton(AF_INET, "127.0.0.1", &destination.sin_addr);

    const auto sent = sendto(
        socket_handle,
        cot_xml.data(),
        cot_xml.size(),
        0,
        reinterpret_cast<sockaddr*>(&destination),
        sizeof(destination));
    close(socket_handle);

    if (sent != static_cast<ssize_t>(cot_xml.size())) {
        error = std::string{"UDP sendto failed: "} + std::strerror(errno);
        return false;
    }
    return true;
}

}  // namespace mesh_comm
