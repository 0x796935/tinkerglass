# Quality of Life (`qol`)

Independent live toggles for common DJI Goggles 3 annoyances (fw `01.00.1600`).

## Features

All toggles are live under **More → tinkerglass → Mods → Quality of Life** (or `tg config qol <key>=0|1`):

| Setting | Default | What it does |
|---|---|---|
| `hide_cal_error` | on | Suppresses persistent camera, vision sensor, gimbal, and IMU calibration error banners/popups (common after swapping O4 cameras or repairs). |
| `hide_geo_warnings` | on | Suppresses FlySafe / airspace / caution-zone banners and popups that can appear mid-flight. |
| `hide_sd_warnings` | off | Suppresses No SD Card, slow card, and storage-full banners (handy when recording only on the O4 Air Unit or bench-testing). |
| `hide_low_power` | off | Suppresses the O4 Air Unit pre-arming Low-Power Mode banner. |
| `hide_diopter_popup` | off | Suppresses phantom diopter/IPD adjustment popups that flash when dials are locked. |
| `block_tap_armed` | on | Blocks double-tap Real View while an O4 aircraft is armed (plus 5 s after disarm), while keeping double-tap working on the ground and always allowing you to close Real View. |
| `stay_awake` | off | Prevents DJI's screensaver and auto-sleep while idle (remember to power off the goggles after flying). |
| `hide_osd_goggles_bat` | off | Hides DJI's stock goggles battery indicator. |
| `hide_osd_sd` | off | Hides DJI's stock goggles and air-unit SD card icons. |
| `hide_osd_rec` | off | Hides DJI's stock REC / capture status icons. |
| `hide_osd_link` | off | Hides DJI's stock signal strength, link, and bitrate indicators. |
| `hide_osd_aircraft` | off | Hides DJI's stock aircraft battery, flight mode, telemetry, and obstacle layer so Betaflight Canvas Mode OSD stays clean. |
| `hide_osd_crosshair` | off | Hides DJI's stock centre crosshair, safety frame, and auxiliary grid lines. |
| `log_debug` | off | Logs each unique DJI notification (`kind`, `code`, caption) and OSD/dialog class name once to the tinkerglass log for troubleshooting. |

## Safety

- **Critical safety warnings are never hidden:** Overheating, high temperature, low/critical battery, failsafe, RTH, motor/ESC, and compass errors are explicitly allowlisted in `rules.h` and always shown regardless of filter settings.
- **Opacity-only OSD suppression:** Hidden OSD views and diopter overlays only have their opacity set to `0` (`bgsupp.h`), never their visibility, so DJI's focus tree stays intact and turning a toggle off restores the exact stock opacity.
- **Coexistence:** Leaves `mods/analog`'s connection/no-signal notifications (`(6, 16)` and `(8, 12)`) untouched and chains cleanly onto `core.display`'s `double_tap` GOT hook.
- **Graceful fallback:** Each subsystem resolves its symbols independently; if a symbol is missing on another firmware, only that toggle stays inactive without affecting `dji_glasses`.

## Build and test

```sh
./tg dev build --only=qol
npx tsx --test mods/qol/test/rules.test.ts
./tg dev push --mods=qol
```
