#pragma once

#include "mesh_comm/mesh_comm.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace mesh_comm {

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
