#include "mesh_comm/tak_udp_sender.hpp"

#include <winsock2.h>
#include <ws2tcpip.h>

namespace mesh_comm {

bool send_tak_cot_udp(std::string_view cot_xml, std::string& error) {
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        error = "WSAStartup failed";
        return false;
    }

    const auto socket_handle = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (socket_handle == INVALID_SOCKET) {
        error = "UDP socket creation failed";
        WSACleanup();
        return false;
    }

    sockaddr_in destination{};
    destination.sin_family = AF_INET;
    destination.sin_port = htons(4242);
    inet_pton(AF_INET, "127.0.0.1", &destination.sin_addr);

    const auto sent = sendto(
        socket_handle,
        cot_xml.data(),
        static_cast<int>(cot_xml.size()),
        0,
        reinterpret_cast<sockaddr*>(&destination),
        sizeof(destination));
    closesocket(socket_handle);
    WSACleanup();

    if (sent != static_cast<int>(cot_xml.size())) {
        error = "UDP sendto failed";
        return false;
    }
    return true;
}

}  // namespace mesh_comm
