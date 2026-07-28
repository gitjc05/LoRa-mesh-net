#include "mesh_comm/tak_cot.hpp"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace mesh_comm {
namespace {

std::tm utc_time(std::time_t time) {
    std::tm output{};
#ifdef _WIN32
    gmtime_s(&output, &time);
#else
    gmtime_r(&time, &output);
#endif
    return output;
}

std::string format_cot_time(std::chrono::system_clock::time_point time) {
    const auto time_t_value = std::chrono::system_clock::to_time_t(time);
    const auto tm_value = utc_time(time_t_value);
    std::ostringstream output;
    output << std::put_time(&tm_value, "%Y-%m-%dT%H:%M:%SZ");
    return output.str();
}

std::string cot_type_from_track_type(std::uint8_t type) {
    if (type == 1) {
        return "a-f-G-U-C";
    }
    if (type == 2) {
        return "a-h-G-U-C";
    }
    return "a-u-G";
}

}  // namespace

std::string make_tak_cot(const GeolocationMessage& message, std::uint32_t sender_node) {
    const auto now = std::chrono::system_clock::now();
    const auto stale = now + std::chrono::minutes{2};

    std::ostringstream output;
    output << std::fixed << std::setprecision(7)
           << "<event version=\"2.0\""
           << " uid=\"mesh-" << std::hex << sender_node << "-track-"
           << std::dec << static_cast<unsigned>(message.track_id) << "\""
           << " type=\"" << cot_type_from_track_type(message.type) << "\""
           << " time=\"" << format_cot_time(now) << "\""
           << " start=\"" << format_cot_time(now) << "\""
           << " stale=\"" << format_cot_time(stale) << "\""
           << " how=\"m-g\">"
           << "<point lat=\"" << message.latitude
           << "\" lon=\"" << message.longitude
           << "\" hae=\"" << message.hae
           << "\" ce=\"9999999.0\" le=\"9999999.0\"/>"
           << "<detail>"
           << "<contact callsign=\"mesh-" << std::hex << sender_node << "\"/>"
           << std::dec
           << "<remarks>track_id=" << static_cast<unsigned>(message.track_id)
           << " prediction_code=" << static_cast<unsigned>(message.prediction_code)
           << "</remarks>"
           << "</detail>"
           << "</event>";
    return output.str();
}

}  // namespace mesh_comm
