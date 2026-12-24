// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// A WebSocket client over TLS (OpenSSL) for the Linux app's links to Homespeak (docs/linux.md). The server's
// certificate is accepted only if the SHA-256 of its DER is the pin, checked inside the TLS handshake, so nothing
// (above all the bearer token) is sent to any other server. There is no CA, no name check and no plain ws://.
//
// One thread owns a client: connect, then poll() to read and the send_* calls to write. Nothing blocks for longer
// than the timeouts given.
#include <openssl/ssl.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// TLS to addr:port (a literal address). `pin`: 64 lower-case hex digits, the certificate that must be presented;
// empty takes whatever is presented (pairing reads the certificate first, then checks it itself).
class TlsConn {
 public:
  enum class Result { Ok, Unreachable, TlsFailed, PinMismatch };
  TlsConn() = default;
  ~TlsConn() { close(); }
  TlsConn(const TlsConn&) = delete;
  TlsConn& operator=(const TlsConn&) = delete;

  Result connect(const std::string& addr, uint16_t port, const std::string& pin, int timeout_ms);
  // The SHA-256 of the certificate the server presented (64 lower-case hex), once the handshake got that far.
  const std::string& peer_sha256() const { return peer_sha256_; }
  // >0: bytes read; 0: nothing yet; -1: closed or failed.
  int read(uint8_t* p, size_t n);
  bool write_all(const uint8_t* p, size_t n, int timeout_ms);
  // Waits until there is something to read (or timeout_ms passes). False on a socket error.
  bool wait_readable(int timeout_ms);
  bool is_open() const { return ssl_ != nullptr; }
  void close();

  // For the verify callback.
  std::string want_pin_;
  std::string peer_sha256_;

 private:
  int fd_ = -1;
  SSL_CTX* ctx_ = nullptr;
  SSL* ssl_ = nullptr;
};

// Reads the certificate the server at addr:port presents, without trusting it or sending anything; false if it
// can't connect (the board's discovery.h fetch_server_certificate).
bool tls_peer_sha256(const std::string& addr, uint16_t port, std::string* sha256_hex, int timeout_ms = 8000);

class WsClient {
 public:
  struct Message {
    bool binary = false;
    std::string data;
  };
  static constexpr size_t kMaxMessage = 2 * 1024 * 1024;

  // TLS (with the pin) and the HTTP upgrade to `path`. `headers`: extra request lines, each ending "\r\n"
  // ("Authorization: Bearer ...\r\n"). On false, *http_status is the server's answer to the upgrade (401, 404, 429,
  // ...) when it sent one, else 0, and *result says how the TLS step went.
  bool open(const std::string& addr, uint16_t port, const std::string& pin, const std::string& path,
            const std::string& headers, int timeout_ms, int* http_status, TlsConn::Result* result, std::string* err);
  bool up() const { return up_; }
  // Counts reads that brought bytes (messages, pongs, anything): the link's liveness (core/link_liveness.h).
  uint32_t rx_count() const { return rx_count_; }
  const std::string& peer_sha256() const { return tls_.peer_sha256(); }
  // Reads for up to timeout_ms and appends whole messages. Answers pings. False once the link is closed (by either
  // side, or a protocol error); the client is then closed.
  bool poll(int timeout_ms, std::vector<Message>* out);
  bool send_text(std::string_view m) { return send_frame(0x1, m); }
  bool send_binary(std::string_view m) { return send_frame(0x2, m); }
  bool send_ping() { return send_frame(0x9, {}); }
  void close();

 private:
  bool send_frame(uint8_t opcode, std::string_view payload);
  TlsConn tls_;
  bool up_ = false;
  std::string rx_;
  std::string frag_;
  bool frag_binary_ = false;
  bool in_frag_ = false;
  uint32_t rx_count_ = 0;
};

// Exposed for tests: "Sec-WebSocket-Accept" for a key.
std::string ws_accept_for(const std::string& key);
// Exposed for tests: parse one frame from buf. Returns the bytes used (0: incomplete, SIZE_MAX: malformed).
struct WsFrame {
  bool fin = false;
  uint8_t opcode = 0;
  std::string payload;
};
size_t ws_parse_frame(std::string_view buf, WsFrame* f, size_t max_payload);
// Exposed for tests: a client frame (masked with `mask`).
std::string ws_client_frame(uint8_t opcode, std::string_view payload, uint32_t mask);
