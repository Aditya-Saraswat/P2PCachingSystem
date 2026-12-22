#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

enum class Opcode : std::uint8_t {
    GET_BLOB = 0x01
};

enum class Status : std::uint8_t {
    OK          = 0x00,
    NOT_FOUND   = 0x01,
    INVALID_REQ = 0x02
};

struct PeerEndpoint{
    std::string host;
    uint16_t port;
};

bool send_all(int fd, const void* buf, std::size_t len);
bool recv_all(int fd, void* buf, std::size_t len);
void fetch_from_peer(const std::string& host, std::uint16_t port, const std::string& hash, const std::filesystem::path& cache_dir);
void run_peer_server(std::uint16_t port, const std::filesystem::path& cache_dir);
void fetch_from_mesh(const std::vector<PeerEndpoint>& peers, const std::string& hash, const std::filesystem::path& cache_dir);