#include "board/discovery.h"

#include <Arduino.h>
#if !defined(NS_NO_PAIRING) || defined(NS_P2_ONLY)
#define NS_DISCOVERY 1
#include <ESPmDNS.h>
#endif
#include <NetworkClientSecure.h>
#include <WiFi.h>
#include <esp_mac.h>
#include <mbedtls/base64.h>
#include <mbedtls/sha256.h>

namespace {

[[maybe_unused]] bool g_mdns_started = false;

std::string hex(const uint8_t* p, size_t n) {
  static const char* kHex = "0123456789abcdef";
  std::string out;
  for (size_t i = 0; i < n; ++i) {
    out += kHex[p[i] >> 4];
    out += kHex[p[i] & 15];
  }
  return out;
}

}  // namespace

#if !defined(NS_DISCOVERY)
// A build without pairing (NS_NO_PAIRING): no mDNS responder linked at all.
bool discover_homespeak(HomespeakAdvert*, const std::string&) { return false; }
#else
bool discover_homespeak(HomespeakAdvert* out, const std::string& want_pin) {
  if (!g_mdns_started) {
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char name[32];
    snprintf(name, sizeof(name), "nightstand-%02x%02x%02x", mac[3], mac[4], mac[5]);  // the Wi-Fi host name
    if (!MDNS.begin(name)) {
      Serial.println("[pair] mDNS didn't start");
      return false;
    }
    g_mdns_started = true;
  }
  const int n = MDNS.queryService("homespeak", "tcp");
  for (int i = 0; i < n; ++i) {
    const IPAddress ip = MDNS.address(i);
    if (ip == IPAddress(0, 0, 0, 0)) continue;
    const auto a = parse_advert(ip.toString().c_str(), MDNS.port(i), MDNS.txt(i, "v").c_str(),
                                MDNS.txt(i, "pin").c_str(), MDNS.txt(i, "name").c_str());
    if (!a) {
      Serial.printf("[pair] ignored a _homespeak._tcp advert from %s (v or pin missing)\n", ip.toString().c_str());
      continue;
    }
    if (!want_pin.empty() && want_pin.compare(0, a->pin16.size(), a->pin16) != 0) {
      Serial.printf("[pair] ignored the advert from %s: its pin %s isn't the one typed\n", ip.toString().c_str(),
                    a->pin16.c_str());
      continue;
    }
    *out = *a;
    return true;
  }
  return false;
}
#endif

bool fetch_server_certificate(const std::string& addr, uint16_t port, std::string* sha256_hex, std::string* pem) {
  NetworkClientSecure probe;
  probe.setInsecure();
  probe.setHandshakeTimeout(15);
  if (!probe.connect(addr.c_str(), port)) return false;
  const mbedtls_x509_crt* crt = probe.getPeerCertificate();
  if (crt == nullptr || crt->raw.p == nullptr) {
    probe.stop();
    return false;
  }
  uint8_t sum[32];
  mbedtls_sha256(crt->raw.p, crt->raw.len, sum, 0);
  *sha256_hex = hex(sum, sizeof(sum));
  size_t b64_len = 0;
  mbedtls_base64_encode(nullptr, 0, &b64_len, crt->raw.p, crt->raw.len);
  std::string b64(b64_len, '\0');
  const bool ok = mbedtls_base64_encode(reinterpret_cast<unsigned char*>(&b64[0]), b64.size(), &b64_len, crt->raw.p,
                                        crt->raw.len) == 0;
  probe.stop();
  if (!ok) return false;
  b64.resize(b64_len);
  std::string p = "-----BEGIN CERTIFICATE-----\n";
  for (size_t i = 0; i < b64.size(); i += 64) p += b64.substr(i, 64) + "\n";
  p += "-----END CERTIFICATE-----\n";
  *pem = p;
  return true;
}
