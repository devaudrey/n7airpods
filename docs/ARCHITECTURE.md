# How it works

This document describes the experimental extension workflow. The 1.1.5 workflow instead builds a replacement
resident from `integration/compatible/` and a matching query-based app. It includes the stock-path volume bridge
and snapshot service. The matching app and resident were tested on one nano. Neither workflow establishes
compatibility with arbitrary modified residents.

n7airpods builds an **app** (the page you see) and an experimental **relocatable resident bridge**. The bridge
calls the existing resident entry and exposes a compatible legacy resident-owned AirPods state through the
trace-chained `hb_extension.h` query protocol. It does not start a transport or install Bluetooth or Home hooks.
The app does not open Bluetooth itself; that design crashed the device during earlier testing.

```
 AirPods ──── classic BT (A2DP audio, AAP control) ───┐
         ──── BLE advertisements (case, lid, ears) ───┤
                                                      ▼
                         nano firmware Bluetooth stack (Open Interface BLUEmagic + Apple C++ layer)
                                                      ▲  existing resident-owned transport
 ┌────────────────────────────────────────────────────┴───────────────────────────────┐
 │ Existing NanoApps/Themer resident              AirPods extension (integration/)       │
 │   original entry owns transport and polling      bridge exposes existing AAP state   │
 └──────────────────────────────────┬─────────────────────────────────────────────────┘
            hb_extension.h query over the chained trace callback
                 hb_aap_state_t: resident BSS, magic + ABI + size checked
 ┌──────────────────────────────────┴─────────────────────────────────────────────────┐
 │ aap_ctl app (LVGL)                            app/aap_ctl/                           │
 │   aap_ui.c      the page, the caches, the animations                                 │
 │   aap_models.c  which AirPods can do what                                            │
 │   aap_ctl.c     glue: reads the state, records intent                                │
 └────────────────────────────────────────────────────────────────────────────────────┘
```

## Why the resident owns Bluetooth

The firmware stores pointers to the receive callback and its buffers inside the L2CAP channel's control block,
and NanoApps unloads an app's image (and its heap) when the app closes. Opening the channel from the app returned
success and then killed the device, twice. The same call made from the resident's dispatch hook works and keeps
working. So:

- A compatible existing resident opens, keeps and decodes the channel. Its state lives in the resident's `.bss`.
- The app **only reads** `hb_aap_state_t` and **records intent** in it: the mode it wants (`req_mode`), a setting
  to change (`req_ctl`), "try to connect" (`want_open`). A tap never touches Bluetooth.
- The resident acts on those on its next poll. While the app is in the foreground the app's frame callback drives
  the poll. On every other screen the resident's own Home-controller timer does, about once a second; Home dispatch
  alone is not enough because it stops when the user leaves the home screen.

## Opening the channel

AirPods connect to the nano for audio as usual (A2DP). The resident waits for that link, then opens the AAP channel
once per link. If the channel does not come up it backs off and tries again, and after three failed attempts it
waits until the link changes or you tap **Try Again**. Once the channel is open it runs the handshake, subscribes to
notifications and reads the device information.

## What the page shows, and where it comes from

| On the page | Source |
|---|---|
| Name, model, serial, firmware | AAP device-information message (opcode `0x1D`) |
| Left / right battery, charging | AAP battery notifications (opcode `0x04`); the last known level is kept and dimmed when a bud is in a closed case |
| Case battery, charging, lid | **BLE advertisements** (Apple manufacturer data, type `0x07`). The case level is not sent over AAP. Levels are 10 % steps; with the proximity key the AirPods hand over on the AAP channel (opcode `0x30`/`0x31`), `aes128.c` decrypts the advertisement's tail for exact levels |
| Listening mode | AAP listening-mode notification (opcode `0x0D`), so a stem squeeze on the buds moves the highlight too |
| Settings | AAP control commands (`09 00 <id> <value> 00 00 00`) |
| Which rows exist | `aap_models.c`: identified by the BLE model id, then the model number, then the name; unknown models get only the basics |

BLE side: the resident taps the stack's per-advertisement handler (read-only; the original always runs afterwards)
and starts its own short scans through the stack's LE central. Several Apple devices advertise nearby, so an
advertisement is only accepted as *yours* if its levels agree with what AAP says, or if it decrypts with your key.

**Settings are write-only on the wire.** The AirPods announce their settings once, at connect, and never echo a
write; only the listening mode is echoed. So the resident records a sent write as the current value, the page
shows that, and if the write could not be sent at all the switch snaps back with a note. A change made on another
device while connected is not seen until the next connect.

## Safety rules the code follows

These come from the failures that preceded this design (the history is in [research/](research/)):

1. Validate the existing state and expose it through a versioned query result.
2. Chain the existing resident entry and trace callback without installing Home or Bluetooth hooks.
3. Control frames are exactly 11 bytes; an extra byte desynchronises the next frame.
4. No Bluetooth work in the touch path. Touch handlers record intent.
5. A return code is not an acknowledgement. The page shows what the AirPods report back.
6. One bounded open per link; a failure backs off and eventually waits for the user.
7. Bluetooth audio must survive everything. If music stops, that is a bug.

The dormant `btlog.c` is a flight recorder: it copies every record the stack logs (and our own breadcrumbs) into a ring in
RAM that `tools/btlog.py` reads over USB while the device keeps running, which replaced guessing and rebooting.
When installed by a resident, it can be switched off by creating `/Apps/Data/btlog.off` on the iPod. The dormant
`did_spoof.c` can present the nano to the AirPods with Apple's Bluetooth-SIG vendor id (as LibrePods does);
it is **off** unless `/Apps/Data/did.on` exists. The current bridge installs neither.

## Extension and NanoApps changes

The bridge in `integration/aap_extension.c` calls the resident entry first. For either known compatible legacy
layout, it wraps `hb_shared.trace` to answer the AirPods service ID and forwards unknown queries and ordinary
trace events. Unknown or incompatible layouts are left untouched; no transport is started. This query chaining
has only synthetic emulator coverage, not a demonstration of real Themer or Layouts compatibility.

The patch `integration/nanoapps-aap.patch` changes only `sdk/hb_lv_surface.c` for an opt-in LVGL back buffer,
first-refresh timing, and RGB565 presentation. It does not patch `system/silver_resident` or change the shared
resident layout. The build can compose an offline candidate from a supplied resident slot, but intentionally does
not publish it until device compatibility and recovery are validated.

## Making the page fast

The nano's CPU is slow and the framebuffer is uncached, so how the page draws matters more than what it draws.

- The app uses a private 96 KiB LVGL pool and renders directly into the framebuffer to reduce the contiguous
  allocation needed at launch. LVGL widgets and libraries the page does not use are left out (`aap_lv_conf.h`).
- LVGL's object validity check is off. It searched the whole page on every call and took almost half of a redraw.
- A full live redraw takes 30-55 ms on the device, too long for a scroll step. When the page is idle it **draws itself
  once** into a picture (`aap_snap.c`), compressed row by row to about 70 KB (`aap_picture.h`). While you scroll,
  `aap_present_picture` unpacks the visible part straight to the display. If the page changed just before a scroll, the
  picture is finished as the scroll starts.
- The page follows the finger and flings by the time that has passed, in fractions of a pixel (`aap_scroll.h`).
- While something moves, each frame starts with a refresh of the display (`aap_refresh.h`), so that every step is shown
  equally long. If the display's signal is missing, this turns itself off (`UIREFOFF`).
- In ARM emulation of the page as a panel, a scroll frame runs about a twelfth of the instructions of the version that
  redrew it. Smoothness on the device has not been measured yet.
- Colours are quantised the same way in both paths, so the picture and the live page agree to the pixel.
- Taps repaint only what changed: setters compare against the current style first, because LVGL repaints on every
  set call even when the value is the same. The selection pill and the switch knob animate over 100-120 ms.
- The typeface is Inter (an open, screen-first face close to the iOS system font), subset to ASCII.

If you build on this: `UIFRM`, `UIPRES`, `UIREN` and `UISNAP` lines in `./start trace` report the
frame rate, present cost, render cost and snapshot state. While scrolling, `UIPRES` no longer includes the wait for the
display; `UIFRM` does.
