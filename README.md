# GTA6 Local Radio

Custom local radio stations for **GTA VI** (Xbox Series v1.0.2.1 running on Windows via **VISE**, **VODKA**, **Larp**, **LMB**, **LarpCity**, **VIctory**, **Vesper**, **YOTIKZ**, and other compatible `larp`-based runners).

Drop folders of music into `stations/` and each subfolder appears as its own station on the in-game radio wheel — routed through the game's WavePlayer mixer at 48 kHz stereo so audio plays from car speakers, muffles behind doors, attenuates with distance, and follows the in-game radio volume.

![In-game GTA VI radio wheel showing custom station, live album cover art, track title/artist, and volume bar](assets/screenshot.jpg)

> **Based on / forked from** [hech765/GTA6-Local-Radio-Mod](https://github.com/hech765/GTA6-Local-Radio-Mod) (MIT License, upstream commit `ae0f323`, v1.2.1).
> This fork preserves the upstream MIT license and copyright header in [LICENSE](LICENSE), and adds MSVC x64 + CMake build support, rotating `radio.log` diagnostics, path/decoder/mixer hardening, a larger lock-free ring buffer with underrun tracking, atomic cache/state writes, and safe live config hot-reload.

---

## Features

- **Up to 32 custom stations:** Each subfolder in `stations/` becomes a separate wheel station (up to 4,096 tracks per station).
- **Audio format support:** `.mp3`, `.flac`, `.wav`, `.ogg`, `.oga`, `.m4a`, `.aac`, `.wma`, and `.opus` decoded via `miniaudio` + `stb_vorbis` with Windows Media Foundation fallback (plus lossless in-place DASH fMP4 defragmentation for fragmented `.m4a` files).
- **Metadata & artwork:** Reads ID3v2/ID3v1, FLAC/OGG/Opus Vorbis comments, and MP4 `ilst` tags (`Artist - Title` fallback to filename). Loads per-station `icon.png` / `logo.png` / `icon.jpg` / `logo.jpg` / `icon.jpeg` (256×256 RGBA8) or generates a vinyl badge, plus embedded / sidecar per-track album covers on the radio wheel (`album_art = true`).
- **Smooth ring-buffered decoding & normalization:** 65,536-frame (~1.36 s @ 48 kHz) lock-free SPSC stereo ring buffer (`~512 KB`), 2,048-frame decode chunks, optional ITU-R BS.1770 K-weighted loudness normalization (`normalize_lufs = true`, target `-14.0` LUFS, ReplayGain-aware) with a soft peak limiter and `NaN`/`Inf` sample sanitization on both decoder and mixer paths.
- **Hardened error handling:** Validates paths against traversal and symlinks outside `stations/`, skips unreadable/corrupt/0-byte files cleanly, caps icon/INI/MP4 atom sizes, stalls playback gracefully with an error log if every track in a station fails, and writes `state.ini` and `loudness_cache.tsv` atomically.
- **Rotating diagnostics (`radio.log`):** Writes timestamped `INFO`/`[WARN]`/`[ERROR]` entries next to `local_radio.asi`, rotates at 2 MB (keeping up to 3 backups: `radio.log.1`–`radio.log.3`), and preserves previous session logs on launch. Logs station count, loaded track counts, ring buffer configuration/underruns, decoder errors, and hook status.
- **Safe config hot-reload:** Automatically detects edits to `local_radio.ini` and per-station `station.ini` every ~2 seconds (`hot_reload = true`) and also reloads on `F9` rescan.
- **Optional streaming links (`links.txt`):** Supports Spotify, Apple Music, YouTube / YouTube Music, Deezer, Tidal, Qobuz, and Plex Media Server URLs (direct zero-server mode via `yt-dlp`, or optional [Sabrina Listens](https://github.com/hech765/sabrina-listens) backend). Local-only stations stay completely offline and never load `winhttp.dll`.
- **Wheel ordering & HUD:** Alphabetical insertion alongside built-in stations by default (`wheel_order = alphabetical`), optional per-station `order =` override, and frameless progress/volume bars (rendered in-frame via VISE's UI bridge when available, or as a Per-Monitor HiDPI layered window on other runners).

---

## Runner Compatibility (VISE & Others)

`local_radio.asi` locates the mapped **GTA VI Xbox Series v1.0.2.1** (`game_scarlett_master.exe`) image dynamically by code signature rather than runner name:

| Runner | Plugin Directory | HUD Rendering |
| :--- | :--- | :--- |
| **VISE** | `plugins/` | Native in-frame UI bridge when `enable_overlay = true` (captured by OBS/ShadowPlay/Game Bar) |
| **VODKA** | `mods/` | Per-Monitor HiDPI layered overlay window (hidden when idle) |
| **Larp / LMB / LarpCity** | `mods/` | Per-Monitor HiDPI layered overlay window (hidden when idle) |
| **VIctory / Vesper / YOTIKZ / Foxhound / Darner / OceanDrive** | `mods/` | Per-Monitor HiDPI layered overlay window (hidden when idle) |

> **Note:** On **VISE**, place `local_radio.asi`, `local_radio.ini`, and `stations/` inside `plugins/`. On all other listed runners, place them inside `mods/`.

---

## Setup

### Manual Install
1. Build or obtain `local_radio.asi`.
2. Copy `local_radio.asi` into your runner's `plugins/` (VISE) or `mods/` (VODKA / Larp / LMB / etc.) folder.
3. Create a `stations/` folder next to `local_radio.asi` and add one subfolder per station:

```text
stations/
  Synthwave FM/
    icon.png        (optional: station logo, or logo.png / icon.jpg / logo.jpg)
    station.ini     (optional: name=, shuffle=, volume=, radio_clock=, pause_with_radio=, order=)
    links.txt       (optional: Spotify / Apple / YouTube / Deezer / Tidal / Qobuz / Plex URLs)
    01 - Track One.mp3
    02 - Track Two.flac
  Hip-Hop/
    song.m4a
```

4. Launch the game once to generate `local_radio.ini` next to `local_radio.asi` (with default settings and comments).

### Installer Script
You can also run [`installer/Install-Local-Radio.cmd`](installer/Install-Local-Radio.cmd) to auto-detect runner folders, pick `plugins/` or `mods/`, optionally set up `yt-dlp` (`tools\yt-dlp\`), create `links.txt`, or pre-sync streaming tracks offline before launching the game.

---

## Configuration & Hot-Reload

Edit `local_radio.ini` next to `local_radio.asi`:

```ini
[general]
stations_dir = stations
shuffle = true
radio_clock = true
remember_position = true
album_art = true
show_hud = true
hot_reload = true
hud_x = 0.50
hud_y = 0.285
# alphabetical (default), first, last, or default
wheel_order = alphabetical

[audio]
volume = 1.0
normalize_lufs = true
target_lufs = -14.0

[controls]
next_key = End
prev_key = Home
pause_key = Pause
vol_up_key = =
vol_down_key = -
rescan_key = F9
controller_wheel_skip = true

[streaming]
enabled = true
mode = auto           # auto, direct, or sabrina
ytdlp_path =          # optional explicit path to yt-dlp.exe
plex_url =            # optional Plex server URL (e.g. http://192.168.1.50:32400)
plex_token =          # optional X-Plex-Token
backend_url = http://127.0.0.1:8000
format = mp3
quality = 320
max_tracks_per_link = 50
session_id =
```

**What hot-reloads safely while in-game (`hot_reload = true` or `F9`):**
- Global: `volume`, `normalize_lufs`, `target_lufs`, `shuffle`, `radio_clock` / `pause_with_radio`, `remember_position`, `album_art`, `show_hud`, `hud_x`, `hud_y`, `hot_reload`, and all `[controls]` keybindings.
- Per-station (`station.ini`): `shuffle`, `volume`, `radio_clock` / `pause_with_radio`.
- Track list changes (adding/removing audio files inside existing station folders) reload when pressing `F9`.

**What requires a game restart:**
- Changing `stations_dir` or `wheel_order`, adding/removing station folders, changing a station's `order=` slot, or re-initializing engine hooks.

---

## Controls

| Action | Keyboard | Controller (hold D-pad Left) |
| :--- | :--- | :--- |
| Next track | `End` | `B` |
| Previous track | `Home` | `X` |
| Play / Pause | `Pause` | `RS` |
| Volume Up / Down (hold to slide) | `=` / `-` | `Y` / `LS` |
| Rescan folders & reload config | `F9` | — |

---

## Building from Source (Windows x64)

### Option A: `build.ps1` (Auto-detects MSVC 2022/2019 or MSYS2 MinGW-w64)

```powershell
# Auto-detect toolchain (prefers MSVC x64 if installed, else MSYS2 mingw64)
powershell -ExecutionPolicy Bypass -File .\build.ps1

# Force a specific toolchain and package release ZIP + SHA256SUMS.txt
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Toolchain msvc -Package
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Toolchain mingw -Package
```

Outputs are written to reproducible paths:
- Plugin: `build/release/local_radio.asi`
- Unit tests: `build/tests/test_core.exe`
- Release bundle (`-Package`): `build/release/GTA6-Local-Radio.zip` & `build/release/SHA256SUMS.txt`

### Option B: CMake + MSVC x64

```powershell
cmake -S . -B build -A x64 -DLR_BUILD_TESTS=ON -DLR_STATIC_RUNTIME=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Both build paths compile C++20 statically with bundled single-header libraries (`third_party/miniaudio.h`, `third_party/stb_image.h`, `third_party/stb_vorbis.c`) and Windows system DLLs only.

A CI workflow is included at [`.github/workflows/build.yml`](.github/workflows/build.yml) to verify MSVC x64 builds and run unit tests on `windows-latest`.

---

## Troubleshooting

1. **Check `radio.log` first** (in `plugins/` on VISE or `mods/` on other runners). Previous runs are automatically rotated to `radio.log.1`–`radio.log.3`. Look for:
   - `summary:` — confirms station count, total tracks, ring buffer size, normalization, and hot-reload status.
   - `[WARN]` / `[ERROR]` — flags corrupt/unplayable audio files, oversized/invalid icons, unsafe paths, decoder HRESULTs, or ring buffer underruns.
2. **Station doesn't show up on the wheel:**
   - Ensure audio files are inside a **subfolder** of `stations/` (or directly in `stations/` with no subfolders), use supported extensions, and aren't symlinks pointing outside `stations/`.
   - Maximum of 32 stations.
3. **"No playable tracks" / station stalled:**
   - Happens after every track in that station failed to open or decoded 0 frames. Replace or fix the files (check `radio.log` for exact filenames and Media Foundation `HRESULT` codes) and press `F9` to retry.
4. **Audio stutters on slow drives:**
   - Look for `audio: ring buffer underrun count increased` in `radio.log`. First-time LUFS scanning runs once per track and caches results in `loudness_cache.tsv`; you can also set `normalize_lufs = false` under `[audio]` to disable loudness probing.
5. **Streaming links (`links.txt`) not syncing:**
   - Check that `streaming.enabled = true` and `yt-dlp.exe` is available under `tools/yt-dlp/yt-dlp.exe` (or on `PATH`). Local-only folders never touch the network.
6. **Hooks fail to install / WavePlayer mismatch:**
   - This mod targets **GTA VI Xbox Series v1.0.2.1**. Another radio mod hooking the same WavePlayer vtable slot will cause `WavePlayer vtable slot 0 mismatch` in `radio.log`; remove conflicting radio mods and relaunch.
7. **On VISE, overlay doesn't record in OBS / Game Bar:**
   - Make sure `enable_overlay = true` is enabled in VISE and `show_hud = true` is set in `local_radio.ini`.

---

## Credits & License

- **Upstream project:** [hech765/GTA6-Local-Radio-Mod](https://github.com/hech765/GTA6-Local-Radio-Mod) (MIT License)
- **Bundled libraries:** `miniaudio`, `stb_image`, `stb_vorbis`
- **License:** MIT — see [LICENSE](LICENSE). Not affiliated with Rockstar Games or Take-Two Interactive.
