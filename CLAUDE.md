# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

The repo holds **two firmwares** for the same clock:
- **`esphome/` (current):** an ESPHome config plus a custom `flip7seg` external display component. New work goes here.
- **Legacy (repo root, `user/`, `web/`, `esp82xx/`):** the original esp82xx-based firmware, kept for reference. It is described further down.

## ESPHome firmware (`esphome/`)

### Build: Docker only
Never install ESPHome or PlatformIO on the host. Run from the repo root:
```sh
docker run --rm -u $(id -u):$(id -g) -e HOME=/config/.esphome/home \
  -v "$PWD/esphome":/config ghcr.io/esphome/esphome:2026.11.0 compile flip7seg-clock.yaml
```
- Use `config` instead of `compile` to only validate the YAML.
- The PlatformIO cache and build output live in `esphome/.esphome/`, which is gitignored. Create `esphome/.esphome/home` once.
- `esphome/secrets.yaml` is gitignored; `secrets.yaml.example` is the template.
- **Component source:** both device configs pull `flip7seg` from GitHub (`esphome-port`, `refresh: 1d`). This mirrors the user's Device Builder, whose config folder contains only the device YAML and `secrets.yaml`.
  - To test local component changes, build a throwaway copy of the config with the commented-out `type: local` source enabled, or have the user push.
  - After a push, delete `esphome/.esphome/external_components/` so the cached clone is refreshed.
- **Never flash, upload or attach to device logs (`run`/`upload`/`logs`, USB or OTA) without asking the user first.** The device is not connected to the dev host.

- Target ESPHome **2026.11.0** (the version the user runs). Pin the image tag; the local `latest` tag can be stale.
- OTA uses `encryption:` (a bare block reuses the `api` key). `ota.password` is deprecated since 2026.9 and warns.

Flash budget (ESP8285, 1 MB): on ESP8266, ESPHome OTA uploads a gzip image that the bootloader unpacks at reboot, so only the *compressed* image has to fit next to the running one. With 2026.11.0 the full config is about 484 KB raw and 350 KB gzipped, against roughly 475 KB free.

### Structure
- `esphome/components/flip7seg/`: display platform modelled on ESPHome's `tm1637`. It provides a writer lambda with `print`/`printf`/`strftime(ESPTime)`/`set_raw`, plus `force_refresh()`, `clear()`, `segment_test()` and `set_pulse_length()`.
  - Segment bits use ESPHome's `0bPABCDEFG` order. The font is ported from the legacy `to7Segment`.
  - Each frame is diffed against the known mechanical state (`current_`/`known_`). Only changed coils are pulsed, one at a time, by a non-blocking state machine in `loop()` (`HighFrequencyLoopRequester` while busy).
  - **After every pulse an all-zero byte is latched.** The legacy firmware left the last DR/DC byte applied, which kept the H-bridge drivers warm.
- `esphome/flip7seg-clock.yaml`: everything else uses stock components.
  - Time: `sntp` with an IANA timezone.
  - Views: the display lambda is a small sequencer driven by the `display_mode` select plus `globals` (`seq_kind`/`seq_step`) for the one-shot IP and date sequences.
  - Control: HA API plus `web_server` entities.
- `esphome/packages/web-preview.yaml` + `esphome/packages/flip7seg-preview.js`: an optional package for a live SVG preview on the web page.
  - `flip7seg-clock.yaml` pulls it from GitHub (`packages: web_preview: url/ref/files`); a local `!include packages/web-preview.yaml` also works.
  - It adds a "Display segments" text sensor (hex `current_`/`known_` per digit, published on change) and `web_server: js_include`.
  - **The JS must stay next to the package YAML.** In 2026.11, file paths are looked up in the main config's folder first, then next to the YAML that declares them. That is what makes the git package work in the Device Builder, where the config folder only has the device YAML.
  - Clear `esphome/.esphome/packages/` after a push so the cached package clone is refreshed.
- `esphome/flip7seg-clock-minimal.yaml`: single-file config for the ESPHome Device Builder. It pulls the component from GitHub (`esphome-port`), so component changes must be pushed before it sees them.

### Hardware protocol (shared by both firmwares)
- **Wiring:** shift register (LSB first) on DATA=GPIO5, CLOCK=GPIO4, LATCH=GPIO12. GPIO2 is avoided because it drives the on-board LED.
- **Control byte:**
  - bit0 `DR`: set the segment.
  - bits1-3: segment row (A=0 G=1 B=2 F=3 C=4 E=5 D=6).
  - bit4 `DC`: reset the segment.
  - bits5-7: digit column (1 = rightmost).
- **Pulse:** latch the byte, hold for about 5 ms, then latch `0x00`.

## Legacy esp82xx firmware

Firmware for an ESP8266/ESP8285 (Wemos D1 mini Lite) that drives a 4-digit flip-segment (electromechanical 7-segment) display as an NTP clock. It is built on Charles Lohr's [esp82xx](https://github.com/cnlohr/esp82xx) framework (web GUI, websocket command interface, mDNS, settings storage), included as a git submodule in `esp82xx/`.

## Legacy build / flash

There are no tests or linters. Build requires the esp-open-sdk toolchain (`ESP_DEFAULT` in `user.cfg`, default `~/esp8266/esp-open-sdk`).

- `git submodule update --init --recursive` — the `esp82xx/` submodule is empty on a fresh clone and **everything** (`include esp82xx/common.mf`, `web/Makefile`, and the `web/*.c|h` symlinks) depends on it. The top-level Makefile auto-attempts this if `TARGET` is undefined.
- `make` — build firmware; `make burn` — flash over serial (`PORT`); `make web` / `make -C web push` — build `page.mpfs` from `web/page/` and push it to the device at `IP` (`web/pushtodev`). Targets come from `esp82xx/main.mf`; check there if unsure.
- `make showvars` — dump make variables.
- Per-machine settings live in `user.cfg` (`CHIP=8285`, device `IP`, serial `PORT`, page title/scripts). `IP` and `PORT` are hardcoded to the author's setup; edit before flashing.

### Patched submodule
`esp82xx_changes.patch` holds local modifications to the esp82xx submodule that this project requires (not committed in the submodule itself). Apply with `cd esp82xx && git apply ../esp82xx_changes.patch`. Notably it: disables the stock `cmd_GPIO` (`g` command, since pins are used by the display), adds a `'7'` case in `issue_command` dispatching to `cmd_SevenSeg` (in `user/custom_commands.c`), and tweaks `web/Makefile` and `web/page/menuinterface.js`. If you change the framework side, regenerate the patch.

## Architecture

- `user/user_main.c` — `user_init`: UART, `CSSettingsLoad`, display init, UDP socket on `COM_PORT`, starts NTP, mDNS, then two timers: a 100 ms `CSTick(1)` framework tick and a **2 s `clock_tick()`** that advances the display. Also an OS task loop calling `CSTick(0)`.
- `user/clock.c` — display state machine. `datetime_display` is the current view (`enum date_time_e` in `clock.h`: HH:MM, date, year, month, IP octets, ...). `clock_tick` (every 2 s) counts down `d_next.wait_ticks`, then switches to `d_next.next` and `clock_select_next` picks the following view (e.g. startup shows IP octets 1–4, then time; at night 22:00–07:59 the time shows `HH M0` — tens of minutes only — to reduce flipping noise, unless `S_FLAG_FORCE_MIN`). Time comes from `sntp_get_current_timestamp()`; `gmt_offset` is set via `clock_set_timezone` / `start_ntp_clock` (offset `100` = "keep current/default").
- `user/flip7seg.c/.h` — hardware layer. Display is driven through a shift register (data GPIO5, clock GPIO4, latch GPIO12; GPIO2 deliberately avoided because it lights the on-board LED). Each flip segment is set by an 8-bit word (row-address bits `RA*`, column/letter bits `CA*`, plus `DR`/`DC` drive bits — see macros in `flip7seg.h`). `cache[5]` remembers current segment state per letter so only changed segments are flipped (flipping is mechanical and has a 5 ms latch delay). `to7Segment`, `do_display_text`, `do_number_to_7seg`, `set7c` are the main entry points.
- `user/time.c/.h` — replacement `localtime`/`mktime`/`sntp_asctime` (the SDK lacks them); valid only through 2100.
- `user/custom_commands.c` — websocket/command handlers. `CustomCommand` (framework hook for `C…` commands: `D<x>` force a display view, `z<digit>` timezone, `N`/`n` start/stop NTP, `F` set raw characters, `T` clear, `X`/`x` flip segment G) and `cmd_SevenSeg` (`7i` info reply: segment cache + date string).
- `vars.h` — `usr_conf_t` persisted in the framework's `SETTINGS.UserData` (size guarded by `BUILD_BUG_ON`); currently largely unused template fields.
- `web/` — web GUI. `web/page/` is the static page packed into an MPFS image; `pushtodev.c`/`execute_reflash.c` are host tools; the rest are symlinks into the submodule.

## Conventions

- Firmware functions use `ICACHE_FLASH_ATTR` to live in flash.
- No `-std` override; code targets the xtensa GCC 4.8.2 from esp-open-sdk (C99-ish, no modern features).
