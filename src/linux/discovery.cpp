// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// board/discovery.h on Linux: the advert through the avahi daemon (the Pi's own mDNS responder), and the certificate
// through OpenSSL (linux/wss.h).
#include "board/discovery.h"

#include <avahi-client/client.h>
#include <avahi-client/lookup.h>
#include <avahi-common/error.h>
#include <avahi-common/malloc.h>
#include <avahi-common/simple-watch.h>
#include <avahi-common/strlst.h>

#include <string>
#include <vector>

#include "linux/sys.h"
#include "linux/wss.h"

namespace {

struct Browse {
  AvahiSimplePoll* poll = nullptr;
  AvahiClient* client = nullptr;
  std::string want_pin;
  std::vector<HomespeakAdvert> found;
  int resolving = 0;
  bool all_for_now = false;
};

std::string txt_value(AvahiStringList* txt, const char* key) {
  AvahiStringList* e = avahi_string_list_find(txt, key);
  if (e == nullptr) return "";
  char* k = nullptr;
  char* v = nullptr;
  size_t n = 0;
  if (avahi_string_list_get_pair(e, &k, &v, &n) != 0) return "";
  std::string out = v != nullptr ? std::string(v, n) : std::string();
  avahi_free(k);
  avahi_free(v);
  return out;
}

void on_resolved(AvahiServiceResolver* r, AvahiIfIndex, AvahiProtocol, AvahiResolverEvent event, const char*,
                 const char*, const char*, const char*, const AvahiAddress* a, uint16_t port, AvahiStringList* txt,
                 AvahiLookupResultFlags, void* userdata) {
  auto* b = static_cast<Browse*>(userdata);
  if (event == AVAHI_RESOLVER_FOUND && a != nullptr && a->proto == AVAHI_PROTO_INET) {
    char addr[AVAHI_ADDRESS_STR_MAX];
    avahi_address_snprint(addr, sizeof(addr), a);
    const auto adv = parse_advert(addr, port, txt_value(txt, "v"), txt_value(txt, "pin"), txt_value(txt, "name"));
    // A wanted pin (16 or 64 hex, lower case) must start with the advert's 16.
    if (adv && (b->want_pin.empty() || b->want_pin.compare(0, adv->pin16.size(), adv->pin16) == 0)) {
      b->found.push_back(*adv);
    }
  }
  avahi_service_resolver_free(r);
  --b->resolving;
}

void on_browse(AvahiServiceBrowser*, AvahiIfIndex iface, AvahiProtocol proto, AvahiBrowserEvent event,
               const char* name, const char* type, const char* domain, AvahiLookupResultFlags, void* userdata) {
  auto* b = static_cast<Browse*>(userdata);
  if (event == AVAHI_BROWSER_NEW) {
    if (avahi_service_resolver_new(b->client, iface, proto, name, type, domain, AVAHI_PROTO_INET,
                                   static_cast<AvahiLookupFlags>(0), on_resolved, b) != nullptr) {
      ++b->resolving;
    }
  } else if (event == AVAHI_BROWSER_ALL_FOR_NOW) {
    b->all_for_now = true;
  }
}

}  // namespace

bool discover_homespeak(HomespeakAdvert* out, const std::string& want_pin) {
  Browse b;
  b.want_pin = want_pin;
  b.poll = avahi_simple_poll_new();
  if (b.poll == nullptr) return false;
  int err = 0;
  b.client = avahi_client_new(avahi_simple_poll_get(b.poll), static_cast<AvahiClientFlags>(0), nullptr, nullptr, &err);
  if (b.client == nullptr) {
    static uint32_t last = 0;
    if (last == 0 || millis() - last > 60000) {
      logf("[mdns] can't reach the avahi daemon: %s", avahi_strerror(err));
      last = millis() | 1;
    }
    avahi_simple_poll_free(b.poll);
    return false;
  }
  AvahiServiceBrowser* sb = avahi_service_browser_new(b.client, AVAHI_IF_UNSPEC, AVAHI_PROTO_INET, "_homespeak._tcp",
                                                      nullptr, static_cast<AvahiLookupFlags>(0), on_browse, &b);
  const uint32_t start = millis();
  // About 3 s, as the boards browse; done early once avahi has answered what it knows and every lookup is back.
  while (sb != nullptr && millis() - start < 3000) {
    if (avahi_simple_poll_iterate(b.poll, 100) != 0) break;
    if (!b.found.empty() && b.resolving == 0 && b.all_for_now) break;
  }
  if (sb != nullptr) avahi_service_browser_free(sb);
  avahi_client_free(b.client);
  avahi_simple_poll_free(b.poll);
  if (b.found.empty()) return false;
  *out = b.found.front();
  return true;
}

bool fetch_server_certificate(const std::string& addr, uint16_t port, std::string* sha256_hex, std::string* pem) {
  if (!tls_peer_sha256(addr, port, sha256_hex)) return false;
  if (pem != nullptr) pem->clear();  // Linux pins the hash itself in the handshake: no PEM trust anchor is needed
  return true;
}
