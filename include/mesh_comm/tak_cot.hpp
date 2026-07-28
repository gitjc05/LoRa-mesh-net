#pragma once

#include "mesh_comm/geolocation.hpp"

#include <cstdint>
#include <string>

namespace mesh_comm {

std::string make_tak_cot(const GeolocationMessage& message, std::uint32_t sender_node);

}  // namespace mesh_comm
