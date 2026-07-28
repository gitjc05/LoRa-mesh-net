#pragma once

#include <string>
#include <string_view>

namespace mesh_comm {

bool send_tak_cot_udp(std::string_view cot_xml, std::string& error);

}  // namespace mesh_comm
