cmake_minimum_required(VERSION 3.20)

project(mesh_net LANGUAGES CXX)

add_library(mesh_comm STATIC
    src/geolocation.cpp
    src/mesh_comm.cpp
    src/protocol.cpp
    src/serial_port.cpp
    src/tak_cot.cpp
)

target_include_directories(mesh_comm
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_features(mesh_comm PUBLIC cxx_std_20)

if(WIN32)
    target_compile_definitions(mesh_comm PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_sources(mesh_comm PRIVATE src/tak_udp_sender_win32.cpp)
    target_link_libraries(mesh_comm PRIVATE ws2_32)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(mesh_comm PRIVATE src/tak_udp_sender_linux.cpp)
endif()

add_executable(mesh_net src/main.cpp)
target_link_libraries(mesh_net PRIVATE mesh_comm)

add_executable(mesh_range_test src/range_test.cpp)
target_link_libraries(mesh_range_test PRIVATE mesh_comm)

include(CTest)

if(BUILD_TESTING)
    add_executable(mesh_comm_tests tests/mesh_comm_tests.cpp)
    target_link_libraries(mesh_comm_tests PRIVATE mesh_comm)
    add_test(NAME mesh_comm_tests COMMAND mesh_comm_tests)
endif()
