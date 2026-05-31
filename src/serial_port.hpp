#pragma once

#include "mesh_comm/mesh_comm.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace mesh_comm {

// Small cross-platform blocking serial wrapper. read() uses short platform
// timeouts so the owning reader thread can send heartbeats and shut down.
class SerialPort {
public:
    SerialPort() = default;
    ~SerialPort();

    SerialPort(const SerialPort&) = delete;
    SerialPort& operator=(const SerialPort&) = delete;

    void open(const SerialConfig& config);
    void close();
    bool is_open() const;

    std::size_t read(std::span<std::uint8_t> buffer);
    void write(std::span<const std::uint8_t> bytes);

private:
#ifdef _WIN32
    void* handle_{};
#else
    int file_descriptor_{-1};
#endif
};

}  // namespace mesh_comm
