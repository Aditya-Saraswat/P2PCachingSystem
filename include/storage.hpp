#pragma once

#include <string>
#include <filesystem>


inline std::filesystem::path make_temp_path(const std::filesystem::path& cache_dir,const std::string& hash);
std::string cache_put(const std::filesystem::path& source_path, const std::filesystem::path& cache_dir = "./cache1");
void cache_get(const std::string& hash, const std::filesystem::path& dest_path, const std::filesystem::path& cache_dir = "./cache1");