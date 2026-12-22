# P2P Caching Sytem

# MessCache

A multithreaded **Peer-to-Peer Content-Addressable Mesh Cache** built in **C++17** using POSIX TCP sockets and OpenSSL SHA-256 deduplication.

Nodes store immutable files addressed by their cryptographic SHA-256 digests, serve blobs concurrently over a custom binary TCP protocol, and automatically fall back across multiple peers while verifying end-to-end data integrity before committing files to local storage.

---

## Features

- **Content-Addressable Deduplicated Storage:** Streams files in 64 KB chunks through OpenSSL's `EVP_MD_CTX` API to compute SHA-256 hashes without loading large files into memory.
- **Crash- & Concurrency-Safe Atomic Writes:** Downloads and local ingests write to process- and thread-unique temporary paths (`<hash>.<pid>.<counter>.tmp`) and commit via atomic `std::filesystem::rename`.
- **Custom Binary TCP Wire Protocol:** Compact, framing-safe protocol with explicit `send_all` / `recv_all` loops, `EINTR` handling, `MSG_NOSIGNAL` protection, and big-endian 64-bit length prefixes (`htobe64` / `be64toh`).
- **End-to-End Integrity Verification:** Every fetched blob is re-hashed on the receiving node and verified against the requested SHA-256 digest before becoming visible in the cache.
- **Multi-Peer Fallback (`mesh-fetch`):** Queries a list of peers sequentially, gracefully skipping offline nodes, missing blobs (`NOT_FOUND`), or corrupted transfers until a verified copy is retrieved.
- **Concurrent Thread-Per-Connection Server:** Handles simultaneous peer downloads using detached `std::thread` workers, RAII `SocketGuard` descriptor management, and mutex-synchronized logging.

---

## Project Structure

```text
mess-cache/
├── CMakeLists.txt          # C++17 build config (OpenSSL::Crypto, Threads::Threads)
├── include/
│   ├── hasher.hpp          # Streaming SHA-256 hashing & hex validation
│   ├── storage.hpp         # Content-addressable put/get & collision-free temp paths
│   └── net.hpp             # RAII SocketGuard, binary wire protocol, TCP server & mesh client
└── src/
    ├── main.cpp            # CLI entrypoint and endpoint parser
    ├── hasher.cpp          # OpenSSL EVP SHA-256 implementation
    ├── storage.cpp         # Atomic filesystem cache operations
    └── net.cpp             # Concurrent TCP server, client fetch, and multi-peer fallback
```

---

## Binary Wire Protocol

### Request Frame (`65 bytes`)

| Field | Size | Description |
| :--- | :--- | :--- |
| `Opcode` | `1 byte` | `0x01` = `GET_BLOB` |
| `Hash` | `64 bytes` | Lowercase ASCII hex SHA-256 digest |

### Response Frame

| Field | Size | Description |
| :--- | :--- | :--- |
| `Status` | `1 byte` | `0x00` = `OK`, `0x01` = `NOT_FOUND`, `0x02` = `INVALID_REQ` |
| `File Size` *(if `OK`)* | `8 bytes` | Unsigned 64-bit integer in network byte order (big-endian) |
| `Payload` *(if `OK`)* | `File Size` | Raw file bytes streamed in 64 KB chunks |

---

## Build Instructions

### Prerequisites

- **OS:** Linux (tested on Ubuntu)
- **Compiler:** GCC or Clang with C++17 support
- **Build System:** CMake ≥ 3.16
- **Libraries:** OpenSSL (`libssl-dev`) and POSIX Threads (`pthread`)

### Compile

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

---

## Usage

### 1. Ingest a File into the Local Cache

Computes the SHA-256 hash and stores the deduplicated blob in `./cache1`:

```bash
./build/mesh_cache put ./sample.bin
```

### 2. Retrieve a Cached Blob to Disk

```bash
./build/mesh_cache get <64-char-sha256> ./restored.bin
```

### 3. Start a Concurrent Peer Node

Listens on `<port>` and serves blobs from `<cache_dir>`:

```bash
./build/mesh_cache serve 9001 ./cache1
```

### 4. Fetch a Blob from a Single Peer

Checks `<cache_dir>` first; on a miss, downloads from `<host>:<port>`, verifies the SHA-256 hash, and commits atomically:

```bash
./build/mesh_cache fetch 127.0.0.1 9001 <64-char-sha256> ./cache2
```

### 5. Fetch with Multi-Peer Fallback (`mesh-fetch`)

Tries peers in order, skipping unreachable nodes or cache misses until a valid copy is retrieved:

```bash
./build/mesh_cache mesh-fetch <64-char-sha256> ./cache3 127.0.0.1:9003 127.0.0.1:9002 127.0.0.1:9001
```

---

