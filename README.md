# S.H.A.M. Reliable UDP Transport Protocol

A custom Layer-4 reliable transport protocol (S.H.A.M. — **Sliding-window Handshake Acknowledgement Multiplexing**) built over unreliable UDP datagrams in C. It mimics core TCP reliability features, including connection handshakes, sliding-window flow control, cumulative acknowledgements, and packet loss recovery.

The project features a client-server architecture with two main modes of operation:
1. **File Transfer Mode**: Reliable transfer of binary/text files with MD5 checksum integrity checks.
2. **Chat Mode**: Concurrent, single-threaded bi-directional chat utilizing non-blocking asynchronous socket multiplexing (`select()`).

---

## Architecture & Features

### 1. Packet Structure (`sham.h`)
The protocol uses a custom header structure of 12 bytes (`__attribute__((packed))`) preceding the payload:
```c
typedef struct {
    uint32_t seq_num;     // Byte-stream sequence number
    uint32_t ack_num;     // Cumulative acknowledgement number
    uint16_t flags;       // Control flags: SYN (0x1), ACK (0x2), FIN (0x4), DATA (0x8)
    uint16_t window_size; // Advertised flow-control window size (in bytes)
} sham_header;
```

### 2. Protocol Handshake
* **Connection (3-Way):** 
  1. `Client` sends `SYN` (initial sequence number `ISN_c`).
  2. `Server` responds with `SYN-ACK` (initial sequence number `ISN_s`, acknowledges `ISN_c + 1`).
  3. `Client` sends `ACK` (acknowledges `ISN_s + 1`).
* **Teardown (4-Way):**
  1. Initiator sends `FIN`.
  2. Receiver responds with `ACK`.
  3. Receiver finishes work and sends its own `FIN`.
  4. Initiator responds with a final `ACK` and both sides close.

### 3. Reliability & Flow Control
* **Sliding Window:** Limits unacknowledged packets in-flight to a fixed maximum window size (default 10 packets).
* **Flow Control:** The receiver advertises its current available buffer space (`window_size`) in every ACK. The sender ensures `LastByteSent - LastByteAcked <= advertised window_size`.
* **Cumulative ACKs:** ACKs represent the next expected byte. Out-of-order packets are buffered, and duplicate/cumulative ACKs are triggered.
* **Retransmission Timeout (RTO):** Standard 500ms timeout. The sender maintains a timer per-packet, retransmitting only the oldest unacknowledged packet upon expiration.

---

## File Layout

* **[sham.h](file:///Users/parth/Projects/Net_Protocol-Suite/networking/sham.h)**: Defines packet header structure, control flags, and shared helper function prototypes.
* **[client.c](file:///Users/parth/Projects/Net_Protocol-Suite/networking/client.c)**: Implementation of the protocol client, including window-management, input reading, connection states, and the client-side select loop.
* **[server.c](file:///Users/parth/Projects/Net_Protocol-Suite/networking/server.c)**: Implementation of the protocol server, including connection state monitoring, file saving, MD5 integrity calculation, and server-side select loop.
* **[Makefile](file:///Users/parth/Projects/Net_Protocol-Suite/networking/Makefile)**: Build instructions targeting compiler flags for OpenSSL and library linking (`-lcrypto`).

---

## Setup & Installation

### Prerequisites
The codebase uses OpenSSL's EVP API to compute MD5 hashes for file transfer integrity checks.

* **macOS:**
  Install OpenSSL via Homebrew:
  ```bash
  brew install openssl
  ```
  *(The included [Makefile](file:///Users/parth/Projects/Net_Protocol-Suite/networking/Makefile) dynamically resolves the Homebrew OpenSSL path using `brew --prefix openssl`).*

* **Linux:**
  Install development packages:
  ```bash
  sudo apt-get install libssl-dev
  ```

### Build Instructions
Run standard `make` inside the `networking/` folder:
```bash
make
```
This generates two binaries: `server` and `client`.

To clean compiled binaries and logs:
```bash
make clean
```

---

## Usage Guide

Both binaries accept command line arguments to configure port, mode, and simulated packet loss.

### 1. Server Configuration
```bash
./server <port> [--chat] [loss_rate]
```
* `<port>`: The port to bind and listen to (e.g. `8080`).
* `[--chat]`: *(Optional)* Activates bi-directional Chat Mode. If omitted, defaults to File Transfer Mode.
* `[loss_rate]`: *(Optional)* Float value between `0.0` and `1.0` indicating packet drop probability (e.g., `0.1` for 10% simulated packet loss).

### 2. Client Configuration

#### A. File Transfer Mode (Default)
```bash
./client <server_ip> <server_port> <input_file> <output_file_name> [loss_rate]
```
* `<input_file>`: Path to local file to transmit.
* `<output_file_name>`: Name of the file to save on the server.

#### B. Chat Mode
```bash
./client <server_ip> <server_port> --chat [loss_rate]
```

---

## Verbose Logging (`RUDP_LOG`)

A detailed log of connection handshakes, sequences, ACKs, timeouts, retransmissions, and dropped packets can be saved. To activate logging, set the environment variable `RUDP_LOG=1` before execution.

**Example execution with logging enabled:**
```bash
# Enable logging and start the server
export RUDP_LOG=1
./server 8080

# Client connection
export RUDP_LOG=1
./client 127.0.0.1 8080 test.txt server_test.txt
```
* Client-side logs are saved to `client.log`.
* Server-side logs are saved to `server.log`.

---

## Simulation Examples

### Running File Transfer with 15% Packet Loss

1. **Start Server:**
   ```bash
   ./server 8080 0.15
   ```
2. **Start Client & Transfer File:**
   ```bash
   ./client 127.0.0.1 8080 large_image.png output_image.png 0.15
   ```
3. **Verify Integrity:**
   Once the file transfer completes and the connection is closed, the server will output the MD5 hash of the saved file:
   ```text
   [INFO] File transfer complete.
   MD5: e10adc3949ba59abbe56e057f20f883e
   ```
   Compare this with the local file hash using the shell command `md5 large_image.png` (macOS) or `md5sum large_image.png` (Linux) to verify byte-per-byte match.
