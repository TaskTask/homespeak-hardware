// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "linux/wss.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/sha.h>
#include <openssl/x509.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

#include "linux/sys.h"

namespace {

std::string hex(const uint8_t* p, size_t n) {
  static const char k[] = "0123456789abcdef";
  std::string s;
  s.reserve(n * 2);
  for (size_t i = 0; i < n; ++i) {
    s += k[p[i] >> 4];
    s += k[p[i] & 0xF];
  }
  return s;
}

std::string b64(const uint8_t* p, size_t n) {
  std::string out(4 * ((n + 2) / 3) + 1, '\0');
  const int len = EVP_EncodeBlock(reinterpret_cast<unsigned char*>(&out[0]), p, static_cast<int>(n));
  out.resize(len > 0 ? static_cast<size_t>(len) : 0);
  return out;
}

// The pin check, inside the handshake: the leaf certificate's SHA-256 (of its DER) is the pin, or (no pin) anything.
int verify_cb(X509_STORE_CTX* store, void* arg) {
  auto* conn = static_cast<TlsConn*>(arg);
  X509* cert = X509_STORE_CTX_get0_cert(store);
  if (cert == nullptr) return 0;
  unsigned char md[EVP_MAX_MD_SIZE];
  unsigned int len = 0;
  if (X509_digest(cert, EVP_sha256(), md, &len) != 1 || len != 32) return 0;
  conn->peer_sha256_ = hex(md, len);
  return conn->want_pin_.empty() || conn->peer_sha256_ == conn->want_pin_ ? 1 : 0;
}

int ms_left(uint32_t deadline) {
  const int32_t d = static_cast<int32_t>(deadline - millis());
  return d > 0 ? d : 0;
}

}  // namespace

TlsConn::Result TlsConn::connect(const std::string& addr, uint16_t port, const std::string& pin, int timeout_ms) {
  close();
  want_pin_ = pin;
  peer_sha256_.clear();
  const uint32_t deadline = millis() + static_cast<uint32_t>(timeout_ms);
  sockaddr_in sa{};
  sa.sin_family = AF_INET;
  sa.sin_port = htons(port);
  if (inet_pton(AF_INET, addr.c_str(), &sa.sin_addr) != 1) return Result::Unreachable;
  fd_ = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
  if (fd_ < 0) return Result::Unreachable;
  const int one = 1;
  setsockopt(fd_, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
  setsockopt(fd_, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof(one));
  if (::connect(fd_, reinterpret_cast<sockaddr*>(&sa), sizeof(sa)) != 0 && errno != EINPROGRESS) {
    close();
    return Result::Unreachable;
  }
  pollfd pfd{fd_, POLLOUT, 0};
  if (poll(&pfd, 1, ms_left(deadline)) != 1) {
    close();
    return Result::Unreachable;
  }
  int soerr = 0;
  socklen_t sl = sizeof(soerr);
  if (getsockopt(fd_, SOL_SOCKET, SO_ERROR, &soerr, &sl) != 0 || soerr != 0) {
    close();
    return Result::Unreachable;
  }
  ctx_ = SSL_CTX_new(TLS_client_method());
  if (ctx_ == nullptr) {
    close();
    return Result::TlsFailed;
  }
  SSL_CTX_set_min_proto_version(ctx_, TLS1_2_VERSION);
  SSL_CTX_set_verify(ctx_, SSL_VERIFY_PEER, nullptr);
  SSL_CTX_set_cert_verify_callback(ctx_, verify_cb, this);
  ssl_ = SSL_new(ctx_);
  if (ssl_ == nullptr || SSL_set_fd(ssl_, fd_) != 1) {
    close();
    return Result::TlsFailed;
  }
  for (;;) {
    const int r = SSL_connect(ssl_);
    if (r == 1) break;
    const int e = SSL_get_error(ssl_, r);
    short ev = e == SSL_ERROR_WANT_READ ? POLLIN : e == SSL_ERROR_WANT_WRITE ? POLLOUT : 0;
    if (ev == 0 || ms_left(deadline) == 0) {
      const bool mismatch = !want_pin_.empty() && !peer_sha256_.empty() && peer_sha256_ != want_pin_;
      ERR_clear_error();
      close();
      return mismatch ? Result::PinMismatch : Result::TlsFailed;
    }
    pollfd p{fd_, ev, 0};
    if (poll(&p, 1, ms_left(deadline)) != 1) {
      close();
      return Result::TlsFailed;
    }
  }
  return Result::Ok;
}

int TlsConn::read(uint8_t* p, size_t n) {
  if (ssl_ == nullptr) return -1;
  const int r = SSL_read(ssl_, p, static_cast<int>(n));
  if (r > 0) return r;
  const int e = SSL_get_error(ssl_, r);
  if (e == SSL_ERROR_WANT_READ || e == SSL_ERROR_WANT_WRITE) return 0;
  ERR_clear_error();
  return -1;
}

bool TlsConn::write_all(const uint8_t* p, size_t n, int timeout_ms) {
  if (ssl_ == nullptr) return false;
  const uint32_t deadline = millis() + static_cast<uint32_t>(timeout_ms);
  size_t off = 0;
  while (off < n) {
    const int r = SSL_write(ssl_, p + off, static_cast<int>(n - off));
    if (r > 0) {
      off += static_cast<size_t>(r);
      continue;
    }
    const int e = SSL_get_error(ssl_, r);
    short ev = e == SSL_ERROR_WANT_READ ? POLLIN : e == SSL_ERROR_WANT_WRITE ? POLLOUT : 0;
    if (ev == 0 || ms_left(deadline) == 0) {
      ERR_clear_error();
      return false;
    }
    pollfd pfd{fd_, ev, 0};
    if (poll(&pfd, 1, ms_left(deadline)) < 0) return false;
  }
  return true;
}

bool TlsConn::wait_readable(int timeout_ms) {
  if (ssl_ == nullptr) return false;
  if (SSL_pending(ssl_) > 0) return true;
  pollfd pfd{fd_, POLLIN, 0};
  const int r = poll(&pfd, 1, timeout_ms);
  if (r < 0) return errno == EINTR;
  return true;
}

void TlsConn::close() {
  if (ssl_ != nullptr) {
    SSL_shutdown(ssl_);
    SSL_free(ssl_);
    ssl_ = nullptr;
  }
  if (ctx_ != nullptr) {
    SSL_CTX_free(ctx_);
    ctx_ = nullptr;
  }
  if (fd_ >= 0) {
    ::close(fd_);
    fd_ = -1;
  }
  ERR_clear_error();
}

bool tls_peer_sha256(const std::string& addr, uint16_t port, std::string* sha256_hex, int timeout_ms) {
  TlsConn c;
  const TlsConn::Result r = c.connect(addr, port, "", timeout_ms);
  if (r != TlsConn::Result::Ok || c.peer_sha256().size() != 64) return false;
  *sha256_hex = c.peer_sha256();
  return true;
}

std::string ws_accept_for(const std::string& key) {
  const std::string s = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
  uint8_t md[SHA_DIGEST_LENGTH];
  SHA1(reinterpret_cast<const unsigned char*>(s.data()), s.size(), md);
  return b64(md, sizeof(md));
}

size_t ws_parse_frame(std::string_view buf, WsFrame* f, size_t max_payload) {
  if (buf.size() < 2) return 0;
  const uint8_t b0 = static_cast<uint8_t>(buf[0]), b1 = static_cast<uint8_t>(buf[1]);
  if ((b0 & 0x70) != 0) return SIZE_MAX;  // no extensions were agreed
  const bool masked = (b1 & 0x80) != 0;
  uint64_t len = b1 & 0x7F;
  size_t pos = 2;
  if (len == 126) {
    if (buf.size() < 4) return 0;
    len = (static_cast<uint8_t>(buf[2]) << 8) | static_cast<uint8_t>(buf[3]);
    pos = 4;
  } else if (len == 127) {
    if (buf.size() < 10) return 0;
    len = 0;
    for (int i = 0; i < 8; ++i) len = (len << 8) | static_cast<uint8_t>(buf[2 + i]);
    pos = 10;
  }
  if (len > max_payload) return SIZE_MAX;
  uint8_t mask[4] = {0, 0, 0, 0};
  if (masked) {
    if (buf.size() < pos + 4) return 0;
    std::memcpy(mask, buf.data() + pos, 4);
    pos += 4;
  }
  if (buf.size() < pos + len) return 0;
  f->fin = (b0 & 0x80) != 0;
  f->opcode = b0 & 0x0F;
  f->payload.assign(buf.data() + pos, static_cast<size_t>(len));
  if (masked) {
    for (size_t i = 0; i < f->payload.size(); ++i) f->payload[i] ^= static_cast<char>(mask[i & 3]);
  }
  return pos + static_cast<size_t>(len);
}

std::string ws_client_frame(uint8_t opcode, std::string_view payload, uint32_t mask_word) {
  std::string out;
  out.reserve(payload.size() + 14);
  out += static_cast<char>(0x80 | opcode);
  const size_t n = payload.size();
  if (n < 126) {
    out += static_cast<char>(0x80 | n);
  } else if (n <= 0xFFFF) {
    out += static_cast<char>(0x80 | 126);
    out += static_cast<char>(n >> 8);
    out += static_cast<char>(n & 0xFF);
  } else {
    out += static_cast<char>(0x80 | 127);
    for (int i = 7; i >= 0; --i) out += static_cast<char>((static_cast<uint64_t>(n) >> (8 * i)) & 0xFF);
  }
  const uint8_t mask[4] = {static_cast<uint8_t>(mask_word >> 24), static_cast<uint8_t>(mask_word >> 16),
                           static_cast<uint8_t>(mask_word >> 8), static_cast<uint8_t>(mask_word)};
  out.append(reinterpret_cast<const char*>(mask), 4);
  for (size_t i = 0; i < n; ++i) out += static_cast<char>(payload[i] ^ mask[i & 3]);
  return out;
}

bool WsClient::open(const std::string& addr, uint16_t port, const std::string& pin, const std::string& path,
                    const std::string& headers, int timeout_ms, int* http_status, TlsConn::Result* result,
                    std::string* err) {
  close();
  *http_status = 0;
  const uint32_t deadline = millis() + static_cast<uint32_t>(timeout_ms);
  *result = tls_.connect(addr, port, pin, timeout_ms);
  if (*result != TlsConn::Result::Ok) {
    *err = *result == TlsConn::Result::PinMismatch ? "certificate doesn't match the pin"
           : *result == TlsConn::Result::TlsFailed ? "TLS handshake failed"
                                                   : "can't connect";
    return false;
  }
  uint8_t keyb[16];
  for (int i = 0; i < 16; i += 4) {
    const uint32_t r = random32();
    std::memcpy(keyb + i, &r, 4);
  }
  const std::string key = b64(keyb, sizeof(keyb));
  const std::string req = "GET " + path + " HTTP/1.1\r\nHost: " + addr + ":" + std::to_string(port) +
                          "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + key +
                          "\r\nSec-WebSocket-Version: 13\r\nUser-Agent: homespeak-screen\r\n" + headers + "\r\n";
  if (!tls_.write_all(reinterpret_cast<const uint8_t*>(req.data()), req.size(), ms_left(deadline))) {
    *err = "the upgrade request didn't go out";
    tls_.close();
    return false;
  }
  std::string head;
  size_t end = std::string::npos;
  uint8_t buf[4096];
  while (end == std::string::npos) {
    if (ms_left(deadline) == 0 || head.size() > 16384) {
      *err = "no answer to the upgrade";
      tls_.close();
      return false;
    }
    if (!tls_.wait_readable(ms_left(deadline))) break;
    const int n = tls_.read(buf, sizeof(buf));
    if (n < 0) {
      *err = "closed during the upgrade";
      tls_.close();
      return false;
    }
    head.append(reinterpret_cast<const char*>(buf), static_cast<size_t>(n));
    end = head.find("\r\n\r\n");
  }
  if (end == std::string::npos) {
    *err = "no answer to the upgrade";
    tls_.close();
    return false;
  }
  rx_ = head.substr(end + 4);
  head.resize(end);
  // "HTTP/1.1 101 Switching Protocols"
  const size_t sp = head.find(' ');
  if (sp != std::string::npos) *http_status = atoi(head.c_str() + sp + 1);
  if (*http_status != 101) {
    *err = "HTTP " + std::to_string(*http_status);
    tls_.close();
    return false;
  }
  std::string lower = head;
  for (auto& c : lower) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
  const size_t a = lower.find("\r\nsec-websocket-accept:");
  if (a == std::string::npos) {
    *err = "no Sec-WebSocket-Accept";
    tls_.close();
    return false;
  }
  size_t v = a + 23;
  while (v < head.size() && head[v] == ' ') ++v;
  const size_t ve = head.find("\r\n", v);
  std::string accept = head.substr(v, ve == std::string::npos ? std::string::npos : ve - v);
  while (!accept.empty() && accept.back() == ' ') accept.pop_back();
  if (accept != ws_accept_for(key)) {
    *err = "bad Sec-WebSocket-Accept";
    tls_.close();
    return false;
  }
  up_ = true;
  in_frag_ = false;
  frag_.clear();
  return true;
}

bool WsClient::send_frame(uint8_t opcode, std::string_view payload) {
  if (!up_) return false;
  const std::string f = ws_client_frame(opcode, payload, random32());
  if (!tls_.write_all(reinterpret_cast<const uint8_t*>(f.data()), f.size(), 10000)) {
    close();
    return false;
  }
  return true;
}

bool WsClient::poll(int timeout_ms, std::vector<Message>* out) {
  if (!up_) return false;
  constexpr size_t kMaxPerPoll = 64;
  constexpr int32_t kMaxPollMs = 200;
  const uint32_t started = millis();
  uint8_t buf[16384];
  bool waited = false;
  for (;;) {
    // Whole frames already buffered first.
    for (;;) {
      WsFrame f;
      const size_t used = ws_parse_frame(rx_, &f, kMaxMessage);
      if (used == SIZE_MAX) {
        logf("[link] a malformed WebSocket frame: closing");
        close();
        return false;
      }
      if (used == 0) break;
      rx_.erase(0, used);
      switch (f.opcode) {
        case 0x0:  // continuation
          if (!in_frag_ || frag_.size() + f.payload.size() > kMaxMessage) {
            close();
            return false;
          }
          frag_ += f.payload;
          if (f.fin) {
            out->push_back(Message{frag_binary_, std::move(frag_)});
            frag_.clear();
            in_frag_ = false;
          }
          break;
        case 0x1:
        case 0x2:
          if (f.fin) {
            out->push_back(Message{f.opcode == 0x2, std::move(f.payload)});
          } else {
            in_frag_ = true;
            frag_binary_ = f.opcode == 0x2;
            frag_ = std::move(f.payload);
          }
          break;
        case 0x8:  // close: answer and stop
          send_frame(0x8, f.payload.substr(0, 2));
          close();
          return false;
        case 0x9:
          send_frame(0xA, f.payload);
          break;
        case 0xA:
          break;
        default:
          close();
          return false;
      }
      if (!up_) return false;
      if (out->size() >= kMaxPerPoll) return true;  // the rest stays buffered for the next poll
    }
    // One poll does a bounded amount of work: whatever is still arriving waits for the next call. (rx_ itself is
    // bounded: a frame over kMaxMessage is refused above as soon as its header is in.)
    if (static_cast<int32_t>(millis() - started) > kMaxPollMs) return true;
    const int n = tls_.read(buf, sizeof(buf));
    if (n < 0) {
      close();
      return false;
    }
    if (n > 0) {
      ++rx_count_;
      rx_.append(reinterpret_cast<const char*>(buf), static_cast<size_t>(n));
      continue;
    }
    if (waited || !out->empty()) return true;
    waited = true;
    if (!tls_.wait_readable(timeout_ms)) {
      close();
      return false;
    }
  }
}

void WsClient::close() {
  up_ = false;
  tls_.close();
  rx_.clear();
  frag_.clear();
  in_frag_ = false;
}
