#include "net.hpp"
#include "hasher.hpp"
#include "storage.hpp"
#include <cerrno>
#include <cstddef>
#include <sys/socket.h>
#include <sys/types.h>
#include <arpa/inet.h>
#include <endian.h>
#include <fstream>
#include <iostream>
#include <netinet/in.h>
#include <stdexcept>
#include <string>
#include <unistd.h>
#include <vector>
#include <thread>
#include <mutex>


namespace fs = std::filesystem;

//RAII guard for sockets
struct SocketGuard {
    int fd;
    explicit SocketGuard(int f) : fd(f) {}
    ~SocketGuard() { if (fd >= 0) close(fd); }
    SocketGuard(const SocketGuard&) = delete;
    SocketGuard& operator=(const SocketGuard&) = delete;
    SocketGuard(SocketGuard&& other) noexcept : fd(other.fd) { other.fd = -1; }
};

//race-free logging function
namespace {
    std::mutex log_mutex;

    void log_error(const std::string& msg) {
        std::lock_guard<std::mutex> lock(log_mutex);
        std::cerr << msg << '\n';
    }
}

//repeatedly calls send until 'len' bytes are sent
bool send_all(int fd, const void* buf, std::size_t len) {

    const char* ptr = static_cast<const char*>(buf);

    std::size_t total_sent = 0;
    
    while(total_sent<len){
        ssize_t n = send(fd, ptr + total_sent, len - total_sent, MSG_NOSIGNAL);
        if(n < 0){
            if(errno == EINTR) continue;
            else return false;
        }
        else if(n==0) return false;

        total_sent += static_cast<std::size_t>(n);
    }
    return true;
}

//repeatedly calls recv until 'len' bytes are sent
bool recv_all(int fd, void* buf, std::size_t len) {
    char* ptr = static_cast<char*>(buf);
    std::size_t total_recvd = 0;
    while(total_recvd < len){
        ssize_t n = recv(fd, ptr + total_recvd, len - total_recvd, 0);
        if(n<0){
            if(errno == EINTR) continue;
            else return false;
        }
        else if(n==0) return false;

        total_recvd += static_cast<std::size_t>(n);
    }
    return true;
}

//send 1-byte status object
void send_status(int fd, Status status) {
    auto code = static_cast<std::uint8_t>(status);
    send_all(fd, &code, sizeof(code));
}

//communicates with the client to send the requested hash
//Note: wrapped in try-catch block because uncatched error will terminate the process, not just the thread
void handle_client(SocketGuard client_fd_guard, const fs::path& cache_dir) {
    try
    {
        int client_fd = client_fd_guard.fd;
        std::uint8_t opcode;
        if(!recv_all(client_fd,&opcode,1)) return;

        if(opcode != static_cast<std::uint8_t>(Opcode::GET_BLOB)){
            send_status(client_fd, Status::INVALID_REQ);
            return;
        }

        char hash_buf[64];
        if(!recv_all(client_fd,hash_buf,64)) return;
        std::string hash(hash_buf,64);

        if(!is_valid_sha256(hash)){
            send_status(client_fd, Status::INVALID_REQ);
            return;
        }

        fs::path blob_path = cache_dir / hash;
        if(!fs::exists(blob_path) || !fs::is_regular_file(blob_path)){
            send_status(client_fd,Status::NOT_FOUND);
            return;
        }
    
        std::ifstream file(blob_path, std::ios::binary);

        if (!file){ 
            send_status(client_fd, Status::NOT_FOUND); 
            return; 
        }

        std::uint64_t file_size = fs::file_size(blob_path);

        send_status(client_fd,Status::OK);
        file_size = htobe64(file_size);
        if(!send_all(client_fd, &file_size, sizeof(file_size))) return;
        size_t BUFFER_SIZE = 65536;
        std::vector<char> buffer(BUFFER_SIZE);
        
        while (file)
        {
            file.read(buffer.data(),BUFFER_SIZE);

            std::streamsize bytes_read = file.gcount();

            if(bytes_read>0){
                if(!send_all(client_fd,buffer.data(),static_cast<std::size_t>(bytes_read))) return;
            }
        }
    }
    catch(const std::exception& e)
    {
        log_error(e.what());
    }
}

//calls accept on requests on port and spins up a thread to handle it
void run_peer_server(std::uint16_t port, const fs::path& cache_dir) {

    fs::create_directories(cache_dir);

    int server_fd_tmp = socket(AF_INET,SOCK_STREAM,0);
    if(server_fd_tmp<0){
        throw std::runtime_error("socket() failed");
    }

    SocketGuard server_fd(server_fd_tmp);

    int opt = 1;
    setsockopt(server_fd.fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);

    if(bind(server_fd.fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr))<0){
        throw std::runtime_error("bind() failed");
    } 
    if(listen(server_fd.fd,SOMAXCONN)<0){
        throw std::runtime_error("listen() failed");
    }

    while(true){
        int client_fd_tmp = accept(server_fd.fd,nullptr,nullptr);
        SocketGuard client_fd(client_fd_tmp);

        if(client_fd.fd<0){
            if(errno == EINTR) continue;
            else{
                throw std::runtime_error("accept() failed");
            }
        }
        try{
            std::thread t(handle_client,std::move(client_fd),cache_dir);
            t.detach();
        }
        catch(const std::exception& e){
            std::cerr << "Error: " << e.what() << '\n';
        }
    }
}

//client side protocol for asking for a file by hash from a particular host:port
void fetch_from_peer(const std::string& host, std::uint16_t port, const std::string& hash, const fs::path& cache_dir) {
    
    if(!is_valid_sha256(hash)) throw std::invalid_argument("Invalid Hash");
    fs::create_directories(cache_dir);
    fs::path dest = cache_dir / hash;
    if(fs::exists(dest) && fs::is_regular_file(dest)){
        std::cout<<"Local Cache Hit!\n";
        return;
    }


    int raw_fd = socket(AF_INET,SOCK_STREAM,0);
    if(raw_fd<0) throw std::runtime_error("socket() failed");
    SocketGuard sock(raw_fd);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    int pton_res = inet_pton(AF_INET, host.c_str(), &addr.sin_addr);

    if (pton_res <= 0) throw std::invalid_argument("Invalid IPv4 address: " + host);

    if(connect(sock.fd,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))<0){
        throw std::runtime_error("Failed to connect to peer");
    }

    std::uint8_t opcode = static_cast<std::uint8_t>(Opcode::GET_BLOB);
    if(!send_all(sock.fd, &opcode, sizeof(opcode)) || !send_all(sock.fd,hash.data(),64)) throw std::runtime_error("Network transfer error");

    std::uint8_t status_raw = 0;
    if(!recv_all(sock.fd, &status_raw, 1)) throw std::runtime_error("Network transfer error");

    if (static_cast<uint8_t>(status_raw) == static_cast<uint8_t>(Status::NOT_FOUND)) throw std::runtime_error("Blob NOT_FOUND on peer");
    if (static_cast<uint8_t>(status_raw) != static_cast<uint8_t>(Status::OK)) throw std::runtime_error("Peer returned protocol error");

    std::uint64_t net_size = 0;
    if(!recv_all(sock.fd, &net_size, sizeof(net_size))) throw std::runtime_error("Network transfer error");
    std::uint64_t remaining = be64toh(net_size);

    fs::path tmp_path = cache_dir / (hash + ".tmp");
    std::ofstream out(tmp_path, std::ios::binary);
    if(!out) throw std::runtime_error("File IO error");
    size_t BUFFER_SIZE = 65536;
    std::vector<char> buffer(BUFFER_SIZE);

    while (remaining>0)
    {
        std::size_t to_read = static_cast<std::size_t>(std::min<std::uint64_t>(buffer.size(), remaining));
        if(!recv_all(sock.fd,buffer.data(),to_read)){
            out.close();
            fs::remove(tmp_path);
            throw std::runtime_error("File IO error");
        }
        out.write(buffer.data(),static_cast<std::streamsize>(to_read));
        if(!out){
            out.close(); 
            fs::remove(tmp_path); 
            throw std::runtime_error("Disk write failed");
        }
        remaining -= to_read;
    }
    out.close();
    
    if(sha256_file(tmp_path)!=hash){
        fs::remove(tmp_path);
        throw std::runtime_error("Hash mismatch");
    }
    fs::rename(tmp_path, dest);
    std::cout << "Fetched " << hash << " into " << cache_dir.c_str() << '\n';
}

//loops through the peers in the vector and gets file from the first one that has
void fetch_from_mesh(const std::vector<PeerEndpoint>& peers, const std::string& hash, const fs::path& cache_dir){
    
    if(!is_valid_sha256(hash)) throw std::invalid_argument("Invalid Hash");
    fs::create_directories(cache_dir);
    fs::path dest = cache_dir / hash;
    if(fs::exists(dest) && fs::is_regular_file(dest)){
        std::cout<<"Local Cache Hit!\n";
        return;
    }

    for(const PeerEndpoint& peer : peers){
        try
        {
            fetch_from_peer(peer.host, peer.port, hash, cache_dir);
            return;
        }
        catch(const std::exception& e)
        {
            std::cerr <<"Peer "<<peer.host<<':'<<peer.port<<" failed: "<< e.what() << '\n';
        }
    }

    throw std::runtime_error("Blob not found on any peer in mesh");
}