#pragma once

#include <filesystem>
#include <string>

bool is_valid_sha256(const std::string& hash);
std::string sha256_file(const std::filesystem::path& filepath);