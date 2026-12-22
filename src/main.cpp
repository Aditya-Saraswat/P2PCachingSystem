#include "../include/hasher.hpp"
#include "../include/net.hpp"
#include "../include/storage.hpp"
#include <iostream>

//populates the PeerEndpoint struct with arg string
void parse_endpoint(const std::string& arg, PeerEndpoint& out) {
    std::size_t colon = arg.rfind(':');
    if (colon == std::string::npos || colon == 0 || colon == arg.size() - 1) {
        throw std::runtime_error("Invalid address");
    }

    std::string host = arg.substr(0, colon);
    std::string port_str = arg.substr(colon + 1);

    int port_val = 0;
    try {
        port_val = std::stoi(port_str); 
    } catch (const std::exception& e) {
        throw std::runtime_error("Invalid Port");
    }

    if (port_val < 1 || port_val > 65535) {
        throw std::runtime_error("Invalid Port");
    }

    out.host = std::move(host);
    out.port = static_cast<uint16_t>(port_val);
    return;
}

//argc-argv mess
int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage:\n"
                  << "  " << argv[0] << " <file_path>\n"
                  << "  " << argv[0] << " put <file_path>\n"
                  << "  " << argv[0] << " get <hash> <dest_path>\n";
        return 1;
    }
    std::string cmd(argv[1]);

    if (argc == 2) {
        try {
            std::cout << sha256_file(argv[1]) << "  " << argv[1] << '\n';
        } catch (const std::exception& e) {
            std::cerr << "Error: " << e.what() << '\n';
            return 1;
        }
        
        return 0;
    }
    else if(argc == 3 &&  cmd == "put"){
        try {
            std::cout << cache_put(argv[2]) << '\n';
        } catch (const std::exception& e) {
            std::cerr << "Error: " << e.what() << '\n';
            return 1;
        }
        return 0;
    }
    else if(argc==4 && cmd == "get"){
        try {
            cache_get(argv[2], argv[3]);
            std::cout<<"Done!\n";
        } catch (const std::exception& e) {
            std::cerr << "Error: " << e.what() << '\n';
            return 1;
        }
        return 0;
    }
    else if(argc == 4 && cmd == "serve"){
        int port_num = std::stoi(argv[2]);
        if (port_num < 1 || port_num > 65535) {
            throw std::invalid_argument("Port must be between 1 and 65535");
        }
        run_peer_server(static_cast<std::uint16_t>(port_num), argv[3]);
    }
    else if(argc == 6 && cmd == "fetch"){
        int port_num = std::stoi(argv[3]);
        if (port_num < 1 || port_num > 65535) {
            throw std::invalid_argument("Port must be between 1 and 65535");
        }
        fetch_from_peer(argv[2],static_cast<std::uint16_t>(port_num),argv[4],argv[5]);
    }
    else if (cmd == "mesh-fetch") {
        if (argc < 5) {
            std::cerr << "Usage: " << argv[0]
                    << " mesh-fetch <hash> <cache_dir> <host1:port1> [host2:port2 ...]\n";
            return 1;
        }

        std::string hash = argv[2];
        std::filesystem::path cache_dir = argv[3];
        std::vector<PeerEndpoint> peers;
        peers.reserve(static_cast<std::size_t>(argc - 4));

        for (int i = 4; i < argc; ++i) {
            PeerEndpoint ep;
            try
            {
                parse_endpoint(argv[i], ep);
            }
            catch(const std::exception& e)
            {
                std::cerr <<"Invalid peer endpoint: "<< argv[i] << '\n';
                return 1;
            }
            
            peers.push_back(std::move(ep));
        }

        fetch_from_mesh(peers, hash, cache_dir);
        std::cout << "Mesh fetch complete: " << (cache_dir / hash) << "\n";
    }
    else{
        std::cerr << "Usage:\n"
                  << "  " << argv[0] << " <file_path>\n"
                  << "  " << argv[0] << " put <file_path>\n"
                  << "  " << argv[0] << " get <hash> <dest_path>\n"
                  << "  " << argv[0] << " serve <port> <cache_dir>\n"
                  << "  " << argv[0] << " fetch <host> <port> <hash> <cache_dir>\n";
        return 1;
    }
}