# Finding Homespeak and pairing

A new screen needs only Wi-Fi and an admin password. Once it is on Wi-Fi it finds [Homespeak](https://homespeak.app)
on the network by itself, shows a 6-digit code, and waits for someone to approve it on Homespeak's Devices page.
Homespeak then gives it its own token, and the screen is driven over its encrypted link (screen protocol 2,
[protocol-2.md](protocol-2.md)). Nothing else is typed into the screen.

This is the firmware side of Homespeak's plan [screen-protocol-2-only.md](https://github.com/TaskTask/homespeak/blob/main/docs/screen-protocol-2-only.md)
(steps 2 and 3). The server side, and what to do on Homespeak's page, is Homespeak's
[Adding a device](https://github.com/TaskTask/homespeak/blob/main/docs/adding-a-device.md#adding-a-device) guide; the
wire messages are in its [protocol.md, "Pairing"](https://github.com/TaskTask/homespeak/blob/main/docs/protocol.md#pairing).

- [Flash and pair a new screen](#flash-and-pair-a-new-screen) (step by step)
- [The device ID](#the-device-id)
- [How it works](#how-it-works)
- [The setup portal and the settings page](#the-setup-portal-and-the-settings-page)
- [The `NS_P2_ONLY` build](#the-ns_p2_only-build)
- [Screens that don't pair](#screens-that-dont-pair) (MQTT and typed settings, unchanged)
- [Troubleshooting](#troubleshooting)

## Flash and pair a new screen

You need: a supported board ([README](../README.md#supported-boards)), a computer with
[PlatformIO](https://platformio.org/install/cli) and a USB cable, the Wi-Fi network's name and password, and a
Homespeak server you can sign in to.

1. **Build and flash** over USB. Pick the build for your board:

   | Board | Default build (MQTT kept as a fallback) | Protocol 2 only (no MQTT) |
   |---|---|---|
   | Sunton 4.3" | `pio run -e nightstand -t upload` | `pio run -e nightstand-p2only -t upload` |
   | Waveshare 7B | `pio run -e nightstand-7b -t upload` | `pio run -e nightstand-7b-p2only -t upload` |
   | CrowPanel 7.0 | (no pairing in this build: see [below](#screens-that-dont-pair)) | `pio run -e crowpanel-7-p2only -t upload` |

   A screen that will only ever talk to Homespeak can take the protocol-2-only build ([below](#the-ns_p2_only-build));
   either build pairs the same way.

2. **Join the screen's setup network.** On first boot the screen shows "Set up this screen" with a network name
   (`nightstand-XXXX`), a password that is new every boot, and a QR code. Join that network from a phone or laptop
   (scan the code); the setup page opens by itself (if not, go to `http://192.168.4.1/`).

3. **Fill in two things:** your Wi-Fi network and its password, and an **admin password** (8 or more characters)
   for the screen's own settings page. Leave Advanced closed. Save. The screen restarts and joins your Wi-Fi.

4. **The screen looks for Homespeak** ("Looking for Homespeak on this network…"). When it finds it, it shows
   **Pair with Homespeak** with a 6-digit **code** and the server's **pin** (16 hex digits in four groups, such as
   `577f ea77 3c74 f5fa`).

   If it keeps looking, the screen can't see Homespeak's mDNS advert (another VLAN, or the advert is off): open
   the address shown under the spinner (`http://<screen>/`, user `admin`, the password from step 3), open
   **Advanced**, type Homespeak's address as `wss://<server>:8766` in **Homespeak / voice server**, leave the token
   blank, and save. With the certificate pin field filled in too, the screen pairs only with that certificate.

5. **Approve it on Homespeak.** Sign in to Homespeak's web page and open **Devices**. The request shows as
   "*nightstand-xxxxxx* wants to pair, code *123456*" with Homespeak's own pin beside it; the screen shows the same
   *nightstand-xxxxxx*, its [device ID](#the-device-id). **Approve only if both the code and the pin match the
   screen.** The pin is what tells you the screen found *your* Homespeak: a different server answering on the network
   would show a different pin. Pick the device (new or existing) and give it a friendly name there if you like
   ("Bedroom"), turn on its display slot, choose the area and approve; leave the screen's ID as the device ID
   (details: Homespeak's
   [Adding a device](https://github.com/TaskTask/homespeak/blob/main/docs/adding-a-device.md#adding-a-device)).

6. **Done.** The screen says "Paired", restarts and connects. It gets its pages from Homespeak's screen engine
   once Homespeak has a screen configuration for it (`screens/<device ID>.yaml` with `protocol: 2`); until then it
   stays on its boot screen: "Waiting for Homespeak to send a page…", with its device ID in the footer.

A request lasts 10 minutes. If nobody approves it, the screen asks again with a new code by itself. A rejected or
refused request waits for a tap on **Try again**.

Later firmware updates go over Wi-Fi ([README, "OTA update"](../README.md#ota-update)).

## The device ID

Every screen has a device ID made from its hardware: `nightstand-` and the last six hex digits of its Wi-Fi MAC
address, such as `nightstand-d1b804` (`device_id_from_mac` in `core/pairing.h`, `board/device_id.h`). Nothing sets
it and nothing stores it, so it can't be changed, two screens never share one, and erasing the screen leaves it as it
was. It is:

- the name the screen pairs under (the pair link's `hw` and suggested `name`) and connects to Homespeak as
  (`/v1/screen?name=<device ID>`);
- its Wi-Fi (DHCP) host name and mDNS name (`nightstand-d1b804.local`) and its MQTT client id;
- shown on the pairing screen, at the top of the settings page, in the boot screen's footer on a screen with no
  MQTT, and in `GET /info` (`"id"`).

A friendly name ("Bedroom", "Office desk") is a label on Homespeak's Devices page, not a setting on the screen.
The screen accepts a pairing only under its own device ID: if Homespeak approves it under another name, it says
**Approved under another ID** and stores nothing. A screen paired by earlier firmware under any other name forgets
that pairing on its first boot with this firmware and asks to pair again.

The **panel name** under Advanced is something else: the NSPanel add-on's name for an MQTT screen's topics
(`cmnd/<panel>/CustomSend`), only in the default builds and only beside an MQTT host. It never names the screen to
Homespeak.

## How it works

All of the protocol logic is portable C++ with unit tests (`src/core/pairing.h`, `test/test_pairing`); the board
side is `src/board/discovery.cpp` (mDNS and the certificate probe), `src/board/pair_link.cpp` (the pair link's
task) and `src/main.cpp` (what the screen shows, and saving the result).

**Which link a screen runs** (`link_plan` in `core/pairing.h`), in this order:

| Settings | Plan | What happens |
|---|---|---|
| Voice server URL **and** token typed | Typed | As before pairing existed: that server, that token, that pin. A typed URL always wins. |
| Paired (token and pin from Homespeak in NVS) | Paired | The panel runs on the paired link. |
| MQTT host and panel name set, no voice | None | MQTT only (protocol 1.0), as before. Never discovers or pairs. |
| Voice server URL typed, no token | PairTyped | Pair with that server. |
| A kept server and pin, no token (Pair again after a refused token) | PairAgain | Pair again with that server, only with that certificate. |
| Only Wi-Fi and the admin password | Discover | Browse mDNS for Homespeak, then pair. |

**Discovery.** After Wi-Fi is up the pair task browses mDNS for `_homespeak._tcp` (`MDNS.queryService`, about 3 s,
every 5 s until found). It takes the first advert with `v=1`, a 16-hex-digit `pin` and an IPv4 address; `name` is
the server's name. The screen answers mDNS itself as `<device ID>.local` (also its DHCP host name).

**Trust on first use, confirmed by pairing.** Before sending anything the screen opens a TLS connection without
checking, takes the certificate the server presents, computes its SHA-256 and closes again. It goes on only if that
SHA-256 starts with the advert's `pin` (or equals the typed pin, if one was typed). It then opens
`wss://<server>/v1/pair` with that certificate as the connection's only trust anchor (mbedTLS), so the whole pair
link, and the token that comes back on it, runs only to that certificate. With no advert pin and no typed pin (a
typed URL), the screen trusts the certificate it was shown, and the person approving compares its pin.

**Typed pin.** A certificate pin typed under Advanced (all 64 hex digits, from Homespeak's `/healthz` or
`homespeak voice-server tls`) narrows this: with a typed server the screen pairs only with that certificate, and with
no server it takes only an advert, and a certificate, with that pin.

**What the pin protects, and what it doesn't.** The advert is unauthenticated, so anything on the screen's network
can advertise `_homespeak._tcp` with its own pin. Such a server can't get a token from your Homespeak (that needs a
signed-in person on its Devices page), but it can answer the screen's request itself. That is why the screen shows
the server's pin, and the Devices page shows Homespeak's: the request you approve must show the same code and pin as
the screen. A screen that says "Paired" without your approval, or whose pin differs from the Devices page, paired with
something else: erase it (BOOT for 3 s at power-on) and pair again, this time with the pin typed under Advanced.
After pairing, an advert can't move a screen to another server: the stored pin decides, an advert that points
elsewhere is tried and dropped if its certificate doesn't match, and only the stored address presenting another
certificate (three times in a row) counts as a changed certificate.

**The pair link** (Homespeak's [protocol.md, "Pairing"](https://github.com/TaskTask/homespeak/blob/main/docs/protocol.md#pairing)):

1. The screen sends `hello` with `proto`, `kind: "display"`, `fw`, and its device ID as both `hw` and the suggested
   `name` (`nightstand-xxxxxx`).
2. Homespeak answers `pair.code` with the 6-digit `code` and its short `pin`. The screen checks that this pin is the
   certificate the link runs over, then shows both.
3. Someone approves on the Devices page. Homespeak sends `pair.ok` with the `token`, the `screen` name and the full
   64-digit `pin`. The screen checks that the full pin is the certificate it connected through, refuses an answer
   without a display slot or with a `screen` other than its device ID, then stores `url`, `token`, `pin` and the
   server's `name` in NVS (keys `hs_url`, `hs_tok`, `hs_pin`, `hs_name`; `board/config_store.cpp`) and restarts.
   The device ID is not stored: it is worked out from the MAC at every boot.
4. `pair.rejected` or `pair.refused` stop and show the reason with **Try again**; `pair.expired` asks again with a new
   code. Pings are answered on the link task, as on the voice link.

**After pairing.** The voice link (`board/voice_link.cpp`) connects to `wss://<server>/v1/screen?name=<device ID>` with
`Authorization: Bearer <token>`, accepting only the certificate whose SHA-256 is the stored pin, exactly as a typed
pin works. Before connecting it browses for the advert once more: if the advert carries the same pin but another
address (Homespeak moved), it tries that address; if the certificate there isn't the pinned one, it goes straight back
to the stored address and ignores adverts for 10 minutes. An advert with another pin is ignored.

**A changed certificate means pairing again.** If the stored address presents a certificate other than the stored
pin (three tries in a row, 30 s apart), the screen does not connect and does not re-trust it. It stops the panel and shows **Homespeak's certificate changed**
with the old pin and a **Pair again** button. Pair again (or **Forget pairing and pair again** on the settings
page) clears the token and pin and restarts into pairing, where the new pin is shown for comparison. Homespeak's
certificate only changes if its `/data/tls` is lost, so an unexpected change is worth checking before pairing.

**Revoked tokens.** Revoking the token on Homespeak (or removing the device, or pairing the same screen again)
closes its link with 4004, and Homespeak answers the reconnect with HTTP 401. Only that definite refusal counts:
three 401s in a row on the `/v1/screen` handshake (`disconnect_is_unauthorized` in `core/pairing.h`; the WebSocket
library doesn't pass the 4004 close code on, so the 401 that follows is what the screen sees). Timeouts, resets and
TLS errors never do. The screen then stops the panel and shows **Removed from Homespeak** with **Pair again**, and
retries only once a minute meanwhile. Pair again drops the token but keeps the server's address, name and full pin
(plan PairAgain): the screen pairs again only with that certificate, shows its code, and one approval on the
Devices page brings it back. **Forget the server and look again** on the settings page drops those too and starts
from discovery.

**What is never done:** nothing is approved without a person on Homespeak's page (API tokens can't approve); no
pin is replaced without a tap; the setup portal never shows or keeps the paired token; pairing only runs over
wss://.

| Screen | When |
|---|---|
| ![Looking for Homespeak](../test/snapshots/sunton-4.3/pair-search.png) | Looking for the advert |
| ![Pair with Homespeak](../test/snapshots/sunton-4.3/pair-code.png) | The code and pin to compare on the Devices page, and the request's device ID |
| ![Waiting for pages](../test/snapshots/sunton-4.3/boot-homespeak.png) | Paired and connected, waiting for Homespeak's first page |
| ![Certificate changed](../test/snapshots/sunton-4.3/pair-cert-changed.png) | A paired screen's server presents another certificate |
| ![Removed from Homespeak](../test/snapshots/sunton-4.3/pair-removed.png) | Homespeak refused the screen's token (revoked, or the device removed) |
| ![Offline page](screenshots/offline.png) | A screen with no MQTT, off its link for 10 s |

## The setup portal and the settings page

The rule: get a device on Wi-Fi first, finish its settings afterwards.

- **Setup portal** (the screen's own Wi-Fi network, first boot or after erasing): Wi-Fi network, Wi-Fi password and
  the admin password. Everything else is folded under **Advanced** and can be left alone.
- Both pages show the screen's **device ID** at the top, read-only.
- **Settings page** on the LAN (`http://<screen>/`, digest auth as `admin`): a **Homespeak** section at the top
  (paired with whom, the pin, and **Forget pairing and pair again**), then Wi-Fi and admin, then
  **Advanced**: MQTT host, port, user, password and the add-on's panel name (not in an `NS_P2_ONLY` build), time zone, the
  Homespeak / voice server URL, voice token, certificate pin, and the voice tile. Advanced opens by itself when
  something in it is set. **Forget the stored voice token** (shown when a token is stored) moves a screen from a
  typed token to pairing with the typed server.
- Erasing everything: hold BOOT for 3 s while powering on.

## The `NS_P2_ONLY` build

`-DNS_P2_ONLY` (envs `nightstand-p2only`, `nightstand-7b-p2only`, `crowpanel-7-p2only`) builds a screen that only
speaks protocol 2 to Homespeak:

- No MQTT client: PubSubClient is not linked, `board/net.cpp` keeps only Wi-Fi, SNTP and its watchdog, and the
  settings page has no MQTT fields. MQTT settings left in NVS by an earlier build are ignored, so such a screen pairs.
- No 1.0 fallback. Off the link for 10 s, the screen shows its **offline page**: the last page dimmed under
  "Homespeak unreachable · reconnecting", with the clock still running and the link retrying. Every screen with no
  MQTT host (a paired screen on the default build too) does the same.
- OTA health: the image is kept once the Homespeak link has been up for 60 s (Wi-Fi alone while still pairing).
- Not there yet (later steps of Homespeak's plan): the light sensor and backlight reach Home Assistant only over
  MQTT today, so a protocol-2-only screen doesn't report them until `[40]` sensor messages exist; OTA through
  Homespeak is a later step too, so updates still go through the screen's own `/update`.

Rolling it out (Homespeak's plan): first the spare 4.3" (voice_dev), then the bedroom screen after a week, the
CrowPanel last. The default builds keep MQTT as before.

## Screens that don't pair

- **MQTT screens** (MQTT host and panel name set, no voice): run exactly as before, on protocol 1.0. They never
  browse mDNS or pair. The default **CrowPanel** build (`crowpanel-7`, the lab wall) leaves pairing out altogether
  (`NS_NO_PAIRING`, about 40 KB of its 4 MB flash); a CrowPanel with only Wi-Fi set shows "Finish setup" as before.
- **Typed voice settings** (URL, token, pin): they win over any pairing. The screen connects as its device ID, so
  the token on the server (Homespeak's `DEVICE_TOKENS`, or `voice-server token <name>`) must be made for that ID.

## Troubleshooting

The serial log (115200 baud) and the settings page's status line say what the screen is doing. Pairing lines start
with `[pair]`.

| On the screen | Log | What to do |
|---|---|---|
| Looking for Homespeak… (for more than a minute) | nothing after `looking for Homespeak` | The advert doesn't reach the screen's network. mDNS doesn't cross VLANs or routers unless something reflects it. Type the server's address under Advanced (step 4), or reflect `_homespeak._tcp` to the screens' network. |
| Connecting to Homespeak at … (stays) | `can't reach <addr>:8766 over TLS` | The screen can't reach port 8766 (firewall between VLANs, wrong address). |
| This isn't the server it claims to be | `isn't the one the advert names` | The certificate doesn't match the advert's pin, or the typed pin. Don't pair; find out what is answering. |
| Homespeak refused the request | `refused: ...` | The reason says which: too many requests waiting (4029), a bad field. Try again later. |
| Pairing was turned down | `rejected on the Devices page` | Someone pressed Reject. Try again when ready. |
| Approved without a screen | | The device was approved without its display slot. Remove it on the Devices page and pair again. |
| Approved under another ID | `paired as <name>` not logged | Homespeak gave the screen a name other than its device ID. Remove it on the Devices page and approve it again under the device ID (a friendly name goes on the device instead). |
| Homespeak's certificate changed | `doesn't match the pin; not connecting` | See [above](#how-it-works): check, then Pair again. |
| Removed from Homespeak | `refused this screen's token (HTTP 401, 3 in a row)` | Its token was revoked or the device removed. Pair again, then approve it on the Devices page (same pin as before). |
| Waiting for Homespeak to send a page… | `[voice] connected` | Homespeak has no `screens/<device ID>.yaml` with `protocol: 2` for this screen yet. |
