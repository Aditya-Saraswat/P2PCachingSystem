#include "../include/storage.hpp"
#include "../include/hasher.hpp"
#include "../include/net.hpp"


#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <atomic>
#include <unistd.h>

namespace fs = std::filesystem;

//Generates unique tmp file names to avoid race conditions during writing
inline std::filesystem::path make_temp_path(const std::filesystem::path& cache_dir,const std::string& hash) {
    static std::atomic<uint64_t> counter{0};
    uint64_t id = counter.fetch_add(1, std::memory_order_relaxed);
    return cache_dir / (hash + "." + std::to_string(getpid()) + "." + std::to_string(id) + ".tmp");
}

//Store file in cache_dir by its SHA-256 hash; return the hash
std::string cache_put(const fs::path& source_path, const fs::path& cache_dir) {

    if(!fs::exists(source_path) || !fs::is_regular_file(source_path)){
        throw std::runtime_error("Source is not a regular file: " + source_path.string());
    }
    fs::create_directories(cache_dir);
    
    std::string hash = sha256_file(source_path);

    fs::path dest = cache_dir / hash;

    if(fs::exists(dest) && fs::is_regular_file(dest)){
        std::cout<<"File already exists\n";
        return hash;
    }
    fs::path tmp = cache_dir /(hash + ".tmp");
    fs::copy_file(source_path, tmp,fs::copy_options::overwrite_existing);
    fs::rename(tmp,dest);

    return hash;

}


// Retrieve cached blob by hash and write it to dest_path
void cache_get(const std::string& hash, const fs::path& dest_path, const fs::path& cache_dir) {
    if(!is_valid_sha256(hash)) throw std::invalid_argument("Invalid hash");
    fs::path src = cache_dir / hash;
    if(!fs::exists(src) || !fs::is_regular_file(src)) throw std::runtime_error("NOT_FOUND");
    fs::copy_file(src, dest_path,fs::copy_options::overwrite_existing);
    return;
}