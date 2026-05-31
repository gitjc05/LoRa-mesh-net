#include "serial_port.hpp"

#include <stdexcept>
#include <string>

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace mesh_comm {

SerialPort::~SerialPort() {
    close();
}

#ifdef _WIN32

void SerialPort::open(const SerialConfig& config) {
    close();
    const auto path = config.device.rfind("\\\\.\\", 0) == 0
                          ? config.device
                          : "\\\\.\\" + config.device;

    const auto handle = CreateFileA(
        path.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        0,
        nullptr,
        OPEN_EXISTING,
        0,
        nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        throw std::runtime_error("Could not open serial device " + config.device);
    }
    handle_ = handle;

    DCB state{};
    state.DCBlength = sizeof(state);
    if (!GetCommState(handle, &state)) {
        close();
        throw std::runtime_error("Could not read serial configuration");
    }
    state.BaudRate = config.baud_rate;
    state.ByteSize = 8;
    state.Parity = NOPARITY;
    state.StopBits = ONESTOPBIT;
    state.fBinary = TRUE;
    state.fParity = FALSE;
    state.fOutxCtsFlow = FALSE;
    state.fOutxDsrFlow = FALSE;
    // Base DUO USB CDC accepts writes without these lines, but it does not
    // stream inbound API frames to Windows hosts until both are asserted.
    state.fDtrControl = DTR_CONTROL_ENABLE;
    state.fDsrSensitivity = FALSE;
    state.fOutX = FALSE;
    state.fInX = FALSE;
    state.fRtsControl = RTS_CONTROL_ENABLE;
    if (!SetCommState(handle, &state)) {
        close();
        throw std::runtime_error("Could not configure serial device");
    }

    COMMTIMEOUTS timeouts{};
    timeouts.ReadIntervalTimeout = 50;
    timeouts.ReadTotalTimeoutConstant = 100;
    timeouts.ReadTotalTimeoutMultiplier = 0;
    timeouts.WriteTotalTimeoutConstant = 1000;
    timeouts.WriteTotalTimeoutMultiplier = 0;
    if (!SetCommTimeouts(handle, &timeouts)) {
        close();
        throw std::runtime_error("Could not configure serial timeouts");
    }
    PurgeComm(handle, PURGE_RXCLEAR | PURGE_TXCLEAR);
}

void SerialPort::close() {
    if (handle_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(handle_));
        handle_ = nullptr;
    }
}

bool SerialPort::is_open() const {
    return handle_ != nullptr;
}

std::size_t SerialPort::read(std::span<std::uint8_t> buffer) {
    if (!is_open()) {
        return 0;
    }
    DWORD bytes_read = 0;
    if (!ReadFile(
            static_cast<HANDLE>(handle_),
            buffer.data(),
            static_cast<DWORD>(buffer.size()),
            &bytes_read,
            nullptr)) {
        throw std::runtime_error("Serial read failed");
    }
    return bytes_read;
}

void SerialPort::write(std::span<const std::uint8_t> bytes) {
    if (!is_open()) {
        throw std::runtime_error("Serial device is not open");
    }
    std::size_t total_written = 0;
    while (total_written < bytes.size()) {
        DWORD bytes_written = 0;
        if (!WriteFile(
                static_cast<HANDLE>(handle_),
                bytes.data() + total_written,
                static_cast<DWORD>(bytes.size() - total_written),
                &bytes_written,
                nullptr)) {
            throw std::runtime_error("Serial write failed");
        }
        total_written += bytes_written;
    }
}

#else

void SerialPort::open(const SerialConfig& config) {
    close();
    file_descriptor_ = ::open(config.device.c_str(), O_RDWR | O_NOCTTY);
    if (file_descriptor_ < 0) {
        throw std::runtime_error(
            "Could not open serial device " + config.device + ": " + std::strerror(errno));
    }

    termios state{};
    if (tcgetattr(file_descriptor_, &state) != 0) {
        close();
        throw std::runtime_error("Could not read serial configuration");
    }
    cfmakeraw(&state);
    if (config.baud_rate != 115200) {
        close();
        throw std::runtime_error("Linux serial backend currently supports 115200 baud");
    }
    cfsetispeed(&state, B115200);
    cfsetospeed(&state, B115200);
    state.c_cflag |= CLOCAL | CREAD;
    state.c_cflag &= ~CSIZE;
    state.c_cflag |= CS8;
    state.c_cflag &= ~PARENB;
    state.c_cflag &= ~CSTOPB;
    state.c_cflag &= ~CRTSCTS;
    state.c_cc[VMIN] = 0;
    // Return after at most 100 ms so the reader loop remains responsive.
    state.c_cc[VTIME] = 1;
    if (tcsetattr(file_descriptor_, TCSANOW, &state) != 0) {
        close();
        throw std::runtime_error("Could not configure serial device");
    }
    tcflush(file_descriptor_, TCIOFLUSH);
}

void SerialPort::close() {
    if (file_descriptor_ >= 0) {
        ::close(file_descriptor_);
        file_descriptor_ = -1;
    }
}

bool SerialPort::is_open() const {
    return file_descriptor_ >= 0;
}

std::size_t SerialPort::read(std::span<std::uint8_t> buffer) {
    if (!is_open()) {
        return 0;
    }
    const auto bytes_read = ::read(file_descriptor_, buffer.data(), buffer.size());
    if (bytes_read < 0) {
        if (errno == EINTR) {
            return 0;
        }
        throw std::runtime_error(std::string{"Serial read failed: "} + std::strerror(errno));
    }
    return static_cast<std::size_t>(bytes_read);
}

void SerialPort::write(std::span<const std::uint8_t> bytes) {
    if (!is_open()) {
        throw std::runtime_error("Serial device is not open");
    }
    std::size_t total_written = 0;
    while (total_written < bytes.size()) {
        const auto bytes_written =
            ::write(file_descriptor_, bytes.data() + total_written, bytes.size() - total_written);
        if (bytes_written < 0) {
            if (errno == EINTR) {
                continue;
            }
            throw std::runtime_error(std::string{"Serial write failed: "} + std::strerror(errno));
        }
        total_written += static_cast<std::size_t>(bytes_written);
    }
}

#endif

}  // namespace mesh_comm
