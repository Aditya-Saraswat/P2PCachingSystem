cmake_minimum_required(VERSION 3.16)
project(mesh_cache LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_compile_options(-Wall -Wextra -Wpedantic)

find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)
add_executable(mesh_cache src/main.cpp src/hasher.cpp src/storage.cpp src/net.cpp)

target_include_directories(mesh_cache PRIVATE include)
target_link_libraries(mesh_cache PRIVATE OpenSSL::Crypto Threads::Threads)
