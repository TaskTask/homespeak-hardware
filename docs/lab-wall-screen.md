# Lab wall screen: data pages

An Elecrow CrowPanel 7.0 (800×480, env `crowpanel-7`, see [boards.md](boards.md#elecrow-crowpanel-70-basic)) on the
wall of the home lab, set up like the nightstands: one more panel in the NSPanel Lovelace UI add-on
(rgregg/nspanel-lovelace-ui), its pages written in that panel's add-on config. Where the nightstands are about
controls, this one is for **reading state from across the room**: is everything up, are the UPSes on mains, is the
internet fine, are the cameras detecting, what is wrong right now.

Status (2026-12-13): built. The firmware draws the add-on's new **`cardData`** page with all six pieces below; the
add-on change is on the fork's `main` (CHANGELOG: "Add `cardData`"). `cardData` needs the panel set to
`model: custom` in the add-on (the device type for this firmware; an NSPanel model refuses the card). The screen stays on all the time (no night
mode).

What stays the same as the nightstands: all content comes from the add-on, the firmware never names an entity or
fetches anything itself, setup is Wi-Fi first in the captive portal then MQTT and the panel name on the LAN page,
and the panel has its own MQTT login.

## The three pages

Drawn by the firmware's own UI code on the desktop (`tools/render`), from what the add-on's `cardData` sent for
real Home Assistant states and 24 h of recorder statistics. Some names are made generic.

| | |
|---|---|
| ![Servers](lab-wall/01-servers.png) **1. Servers** (`top-bottom`): four stat tiles with 24 h sparklines over a two-column status list, problems first. | ![Network and power](lab-wall/02-network-power.png) **2. Network and power** (`grid`): a 24 h trend, two stat tiles, three gauges, a status list. |
| ![Cameras and alerts](lab-wall/03-cameras-alerts.png) **3. Cameras and alerts** (`columns-60`): camera status in two columns with a row of stat tiles under it, and the problems list. | |

## The pieces

A page is one `cardData` with a `layout` and up to four **sections**. The add-on formats every value (number,
unit, rounding, "3 d") and picks every level from thresholds in the config; the firmware only lays out and draws.
Status is never colour alone: each state has its own icon (check, alert, cross) and down rows say "Down".

1. **Header strip** (every data page): title, page dots, problem badge ("2 problems" tinted by the worst
   severity, or "All OK"), clock. Tapping the badge opens the card holding the problems list.
2. **Stat tiles** (`stats`): 1 to 8 tiles, 1 to 4 columns. Icon, label, big value and unit, an optional sub-line,
   an optional sparkline, and a status icon when the level is warning or worse.
3. **Status list** (`status`): state icon, name, a detail on the right ("up 3 d", "0.4 ms", "Down · for 3 d").
   One or two columns; a summary in the section header ("10 of 11 up"); problems can sort first.
4. **Trend** (`trend`): one series over a window, as a filled line on gridlines, with the current value big and
   two stats (peak, average) beside it.
5. **Gauges** (`gauge`): 1 to 4 arcs (240°) with the value in the middle and label and sub-line under them.
6. **Problems** (`alerts`): what is wrong now, worst first, as tinted cards (severity icon, title on up to two
   lines, severity word and sub-line), then quieter one-line notes ("13 updates available"). The problem count of
   every data page of the panel feeds the header badge.

Layouts (`core/data_layout.*`, tested natively):

| layout | sections |
|---|---|
| `full` | stacked top to bottom |
| `top-bottom` | the first across the top (its tiles' height), the rest side by side under it |
| `columns` / `columns-60` | the last on the right (50/50 or 60/40), the others stacked on the left |
| `grid` | 2×2 with a 60/40 column split (three sections: the third spans the bottom) |

A row of stat tiles that shares a column takes the height its tiles need; other sections share the rest.

The config keys are in the add-on's docs (`docs-standalone/docs/cards.md`, "`cardData`").

## Protocol

On `cmnd/<panel>/CustomSend`, after `pageType~cardData`:

```
entityUpd~<title>~<prev nav, 6>~<next nav, 6>~<layout>~<page>~<pages>~<problems>~<problem level>~<problems card>
         ~<n sections>~<type>...
sectionUpd~<i>~<type>~<title>~<summary>~<columns>~<n items>~<item fields>...
trendUpd~<i>~<item>~<lo>~<hi>~<v,v,...>            values 0-255 between lo and hi; an empty value is a gap
```

Item fields: stats `entity~icon~label~value~unit~sub~level~trend(1/0)`; status `entity~state~name~detail`
(state `up`, `warn`, `down`, `unknown`); gauge `entity~name~value~unit~sub~permille~level`; alerts
`entity~severity~title~sub` (severity `critical`, `serious`, `warning`, `note`); trend
`entity~icon~label~value~unit~stat1~stat2~level`. Level: empty none, 0 ok, 1 warning, 2 serious, 3 critical.

The add-on sends only what changed (the header when it changes, a section when its text changes, a sparkline when
its points change), at most once a second, and everything again on a new page view. The firmware rebuilds the page
on `entityUpd` and redraws one section in place on `sectionUpd`/`trendUpd`; a section whose tiles need another
height (the first items, a sparkline appearing) lays the page out again. The longest message on the three pages
above is about 650 bytes, well inside the 8 KB MQTT buffer. The badge sends the usual
`event,buttonPress2,navigate.<card>,button`, and a swipe presses the prev/next nav buttons. A page opened from a
button (hidden from the carousel) comes with a prev nav button and no next: it draws that one as a back tile at
the header's left, with its icon (a chevron when it has none), and the title moves over for it. Carousel pages
show no nav tiles (`test/snapshots/*/data-opened.png`).

Sparklines and trends: the add-on asks HA's websocket for `recorder/statistics_during_period` (5-minute means,
for sensors with a `state_class`), falling back to `history/history_during_period`, on first use and then every
5 minutes, and buckets the result into 48 points (time-weighted). Nothing new in HA or the firmware's network
code.

## Power and the clock

Always on: the panel's config sets `screensaver: {disable: true}` (the add-on starts the panel on its first
card instead of the screensaver clock), `sleepTimeout: 0` (the firmware never goes to the screensaver) and
`sleepBrightness`/`screenBrightness` 100. `sleepTimeout: 0` alone is not enough: without `disable` the add-on puts
every panel on its screensaver at each startup, so the screen shows only a clock until it is touched. The CrowPanel's backlight is on/off only (boards.md), so any non-zero
level is fully lit. The header clock is the add-on's `time~`, or the firmware's SNTP fallback.

## Flash

`crowpanel-7` uses about 1.93 MB of its 2,031,616-byte OTA slot (95.2%, about 95 KB free; December 2026) with the data pages,
which cost about 19 KB. The board's icon subset (`assets/mdi_subset.txt`) has the icons the example config uses;
an icon it does not have draws as nothing.

## Renders without a board

`pio run -e native-render` builds the UI for the desktop; it reads a file of add-on payloads and saves the
screen at each `@shot` line. See [tools/render/README.md](../tools/render/README.md).

## Not built (by choice)

Night mode and wake on a critical problem (the screen is always on); page rotation; camera pictures (cameras are
status and numbers only); taps on tiles (the page is read-only apart from the badge, the swipe and
a hidden page's back tile).
