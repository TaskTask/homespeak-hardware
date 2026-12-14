# Lab wall screen: data pages (proposal)

Status: proposal for review (2026-12-13). Nothing here is built yet except the board support
(`crowpanel-7`, see [boards.md](boards.md#elecrow-crowpanel-70-basic)). Pick the cards and answer the questions at
the end before any page code is written.

## Intent

A third screen on the same firmware: an Elecrow CrowPanel 7.0 (800×480) on the wall of the home lab. It is set up
like the nightstands, as one more panel in the NSPanel Lovelace UI add-on (rgregg/nspanel-lovelace-ui), with its
pages written in that panel's add-on config. Where the nightstands are about **controls** (lights, shades,
climate), this one is about **reading state from across the room**: is everything up, how full is storage, did the
backups run, are the cameras recording, what is wrong right now.

What stays the same as the nightstands:

- All page content comes from the add-on. The firmware never names an entity, and never fetches anything itself
  (no outbound HTTP). Values arrive over the existing MQTT link.
- Setup: Wi-Fi first in the captive portal, then MQTT and the panel name on the LAN page.
- Its own MQTT login (see "What is needed" below).
- The header buttons, swipe between pages, tap to wake.

## Mockups (800×480)

Sample data, drawn with the firmware's fonts and theme colours by `tools/lab_mockups.py`.

| | |
|---|---|
| ![Servers](lab-wall/01-servers.png) **1. Servers**: header strip, four stat tiles with 24 h sparklines, status list of VMs and containers. | ![Network and storage](lab-wall/02-network-storage.png) **2. Network and storage**: a trend card, two small stat tiles, three gauges, a backups status list. |
| ![Cameras and alerts](lab-wall/03-cameras-alerts.png) **3. Cameras and alerts**: a camera status list with a stat footer, and the problems list. | ![Night](lab-wall/04-night-wake-on-critical.png) **4. Night**: the screen is off; a critical alert turns it on to this card. |

## The cards

Six reusable pieces. A page is one **`cardData`** with a layout and up to four **sections**, each section one of
the types below (the mockups are each one `cardData`). The header strip is on every data page.

Every value is formatted by the add-on (number, unit, rounding, "6 h ago"), and every colour is chosen by the add-on
from thresholds in the config, the same way it already sends icon colours today. The firmware only lays out and
draws. Status is never colour alone: each state has its own icon (check, alert, cross) and a word ("Down",
"Slow", "Late").

### 1. Header strip (every data page)

Page title, page dots, an alert badge ("3 alerts", or "All OK"), the clock. Tapping the badge opens the
problems page. 56 px tall.

```yaml
  alertBadge:                       # optional; the count comes from a template or an entity
    count: "{{ states('sensor.lab_problem_count') }}"
    navigate: navigate.problems
```

### 2. Stat tiles (`type: stats`)

1 to 8 tiles (1×1 up to 4×2). Each: icon, label, big value and unit, an optional sub-line ("45.4 of 64 GB"),
optional sparkline, optional threshold colour and status icon. Tapping a tile can open HA's more-info as the
add-on does today (`popupNotify`-style detail), or nothing.

```yaml
    - type: stats
      columns: 4
      entities:
      - entity: sensor.pve1_cpu_usage
        name: CPU
        icon: mdi:cpu-64-bit
        trend: 24h                      # sparkline; see "Data paths"
        thresholds: {warning: 70, critical: 90}
      - entity: sensor.pve1_memory_usage
        name: Memory
        icon: mdi:memory
        sub: "{{ states('sensor.pve1_memory_used') }} of 64 GB"
        thresholds: {warning: 70, critical: 90}
```

### 3. Status list (`type: status`)

Up/down rows: state icon, name, a detail on the right ("up 12 d", "412 ms", "Down · since 02:10"). One or two
columns, up to 6 rows per column; a summary in the section header ("11 of 12 up"). Down and degraded rows can
sort to the top (`sort: problems_first`). The state comes from a binary_sensor (Uptime Kuma, Proxmox, ping), or a
template for anything else.

```yaml
    - type: status
      title: VMs and containers
      columns: 2
      sort: problems_first
      entities:
      - entity: binary_sensor.vm_home_assistant_status
        name: home-assistant
        detail: "up {{ relative_time(states.sensor.vm_home_assistant_uptime.state | as_datetime) }}"
      - entity: binary_sensor.uptime_kuma_grafana
        name: grafana
        warning: "{{ states('sensor.uptime_kuma_grafana_response') | int(0) > 300 }}"
        detail: "{{ states('sensor.uptime_kuma_grafana_response') }} ms"
```

The backups list on page 2 is the same section with `state:` templates on timestamp sensors ("late" when the
last run is older than a set age).

### 4. Trend (`type: trend`)

One series over a time window (1 h / 24 h / 7 d), as an area line with the current value big, min/max or
peak/average beside it, and light gridlines. One series per trend, one axis; two measures are two trends.

```yaml
    - type: trend
      entity: sensor.wan_download
      name: Internet download
      icon: mdi:download-network
      window: 24h
      points: 48
      floor: 0
```

### 5. Gauge (`type: gauge`)

1 to 4 arc gauges (240°) for a value in a known range: pool usage, UPS load, battery. Value and unit in the middle,
label and sub-line under it, arc colour from thresholds.

```yaml
    - type: gauge
      title: Storage pools
      entities:
      - entity: sensor.nas_tank_used_percent
        name: tank
        sub: "{{ states('sensor.nas_tank_used') }} of 8 TB"
        min: 0
        max: 100
        thresholds: {warning: 85, critical: 95}
```

### 6. Problems list (`type: alerts`)

What is wrong right now, worst first: a tinted card per problem with severity icon and word, a title and a
sub-line (how long, where). Below them, quieter one-liners (updates available). The add-on builds the list from
rules in the config: each rule is an entity or template plus a severity and a message. A rule that is true is a
problem; the count feeds the header badge.

```yaml
    - type: alerts
      title: Problems
      rules:
      - when: "{{ is_state('binary_sensor.side_gate_camera_status', 'off') }}"
        severity: critical
        title: Side gate camera offline
        sub: "{{ relative_time(states.binary_sensor.side_gate_camera_status.last_changed) }} · frigate"
      - entity: binary_sensor.nas_disk_3_smart
        severity: serious
        title: "nas: disk 3 SMART warning"
      - when: "{{ (now() - states('sensor.photos_backup_last') | as_datetime).days >= 2 }}"
        severity: warning
        title: Photos backup is late
      footer:
      - "{{ states.update | selectattr('state','eq','on') | list | count }} updates available"
```

Rules rather than "everything in an HA group that is on" keeps the wording on the screen readable; a generic
"any `binary_sensor` with `device_class: problem` that is on" rule can be one more option.

### Layouts

`cardData` takes a `layout` from a short fixed list, so the firmware does not need a general layout engine:

| layout | sections | used by |
|---|---|---|
| `full` | 1 | a single big trend, or a long status list |
| `top-bottom` | 2: a row of tiles over one section | page 1 |
| `columns` | 2 side by side (50/50 or 60/40) | page 3 |
| `grid` | 4: 2×2 (60/40 columns) | page 2 |

## How it reaches the panel

The add-on already turns `cards:` into `pageType~<card>` and `entityUpd~...` lines on `cmnd/<panel>/CustomSend`.
`cardData` follows the same pattern, with one addition so a single changing value does not resend the page:

```
pageType~cardData
entityUpd~<title>~<nav>~<layout>~<n sections>~<section header fields>...
sectionUpd~<i>~<type>~<item count>~<item fields>...     one section, on any change in it
trendUpd~<i>~<item>~<lo>~<hi>~<v1>,<v2>,...              sparkline / trend points, 0-255 scaled to lo..hi
```

Items carry the strings the add-on already uses (icon glyph, RGB565 colour, name, value text), plus a state code
for status rows and a severity for problems. The longest page (12 status rows) is about 1.5 KB, well inside the
panel's 8 KB MQTT buffer. Taps go back as the existing `event,buttonPress2,<entity>,...` events.

This is an **add-on change** (a new card class in `ha_cards.py`, its config schema, and the editor form) as
well as firmware, which the nightstand design kept out of scope. It is additive: the nightstands never see
`cardData`.

## Data paths

| Data | Source in HA | Path | New? |
|---|---|---|---|
| Current values, states | any entity (Proxmox VE, Glances, Uptime Kuma, UniFi / OPNsense, Speedtest, Synology / TrueNAS, NUT, Frigate, `update.*`) | the add-on's existing `subscribe_entities` | no |
| Computed values (counts, ages, "11 of 12 up") | templates | the add-on's existing template subscriptions (`render_template`) | no |
| Sparklines and trends | the recorder | the add-on asks HA's websocket for `recorder/statistics_during_period` (5-minute statistics, for sensors with a `state_class`) or `history/history_during_period` (anything), on page open and then every 5 minutes, and appends live state changes in between | **yes, in the add-on** (one new websocket call; nothing new in the firmware or HA) |
| Camera pictures | Frigate snapshots | would need the add-on to fetch, scale and JPEG-encode an image and send it over MQTT in pieces, and a decoder in the firmware | **not proposed**: cameras are shown as status and numbers only |

Everything stays on HA → add-on → MQTT → panel. The firmware still makes no outbound request.

## Refresh

- **State changes** are pushed as they happen. The add-on coalesces each section to at most one `sectionUpd`
  every 2 s, so a chatty sensor (network throughput) cannot flood the panel. Values that change every second are
  better sampled: a `refresh: 30s` option on an item sends its latest value on that period instead of on change.
- **Trends**: refetched every 5 minutes (the statistics granularity), and on page open.
- **Clock**: as today (`time~` each minute, the SNTP fallback after 2 minutes without one).
- **Firmware**: a `sectionUpd` updates the labels, arcs and lines in place, never rebuilding the page, so there
  is no flash and LVGL only redraws what changed. A section that has heard nothing for 10 minutes greys its values
  and shows its age, so a stuck feed is visible.
- **Rotation**: optional `cycle: 30s` on the panel to step through the data pages when nobody touches it; the
  problems page can be pinned to show whenever there is a critical problem.

## Night, and when nobody is there

The CrowPanel's backlight is **on/off only** (see boards.md), so there is no dim level: the screen is either fully
lit or off (black layer plus backlight off, as the nightstands do in a dark room). Proposed:

- **Off when the lab is empty.** A `wakeEntity` on the panel (an occupancy or motion sensor in the lab): the screen
  is on while it is `on` and for `sleepTimeout` after. This needs a small add-on change (today the add-on only
  sends its dim levels). Without it, `sleepTimeout` plus tap to wake works today.
- **Off at night** on a schedule (`dimmode` sleeping brightness 0 between set hours) whatever the sensor says.
- **Woken by a critical problem**, day or night, to the card in mockup 4 (configurable per rule:
  `wake: true`). Tap opens the problems page; it goes back to off after the timeout once acknowledged.
- A VEML7700 on the CrowPanel's I2C header works with the existing light sensor code, but with on/off only it
  would just switch the screen off in a dark room, which the presence rule covers better.
- No burn-in concern on this LCD, so no pixel shifting; the screen is static while on.

## Build order once chosen

1. Firmware: `cardData` with the `full` layout and the status list; add-on: `cardData` + `status` +
   `sectionUpd`. End to end on the wall.
2. Stat tiles, header strip, problems list.
3. Gauges, then trends (the add-on's history call).
4. Wake on presence / critical (add-on side).

Each card's geometry goes in `src/core/layout.*` with native tests, as the existing cards do. Flash budget: 172 KB
free in the `crowpanel-7` slot; the cards are drawn with existing LVGL widgets (arc, line, label), so the estimate
is 20–40 KB.

## What is needed from Ryan

- An MQTT login for this panel only: an asb credential `home-mqtt-<panel name>` (e.g. `home-mqtt-lab-wall`) and the
  matching broker user, created by Ryan. Not shared with any other device.
- The panel name (it sets the topics `cmnd/<name>/` and `tele/<name>/`).

## Questions to choose the pages

1. **Which pages?** The three in the mockups (servers, network + storage, cameras + alerts), or a different
   split? Is there a "lab overview" first page with one line per area?
2. **Which cards to build first?** All six, or start with status list + stat tiles + problems list and add
   trends/gauges later?
3. **What runs in the lab, and how does HA see it today?** (Proxmox VE integration, Glances, Uptime Kuma,
   UniFi or OPNsense/pfSense, NAS integration, NUT for the UPS, Frigate.) This decides which entities exist and
   whether some values need template sensors first.
4. **Sparklines from HA history:** OK to add the history call to the add-on? Which window (1 h, 24 h, 7 d)?
5. **Problems:** which conditions count as critical, serious, warning? Should critical problems wake the screen
   at night?
6. **When nobody is looking:** is there a presence or motion sensor in the lab for `wakeEntity`? Night hours?
7. **Rotation:** should it cycle through pages untouched, and how often?
8. **Touch:** is it read-only (taps only wake and change page), or should tiles open details or run actions
   (restart a container, acknowledge a problem)?
9. **Camera pictures:** is status-only enough, or are snapshots worth a new image path (add-on encodes, firmware
   decodes)?
10. **Backlight:** worth a bench test of PWM on GPIO 2 (`-DNS_CROWPANEL_BL_PWM`) when the board is next on the
    bench?
