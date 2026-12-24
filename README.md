<div align="center">

# Aerial Glass

**An ultra-fast, locked 60 FPS native C + OpenGL ES 2.0 launcher for LG webOS TVs — inspired by Apple tvOS and iOS Spatial Lock Screen.**

[![Release](https://img.shields.io/github/v/release/baba2077/aerial-glass-webos?style=flat-square&color=blue)](https://github.com/baba2077/aerial-glass-webos/releases/latest)
[![License: MIT](https://img.shields.io/badge/license-MIT-green?style=flat-square)](LICENSE)
[![Platform](https://img.shields.io/badge/platform-LG%20webOS%20(ARMv7)-informational?style=flat-square)]()
[![Stack](https://img.shields.io/badge/stack-C99%20%7C%20SDL2%20%7C%20GLES2-orange?style=flat-square)]()

<img src="docs/images/hero_aurora.jpg" alt="Aerial Glass running Lofoten Aurora scene" width="100%" />

</div>

---

## Why Native C?

Standard webOS launchers run inside Chromium, consuming **150+ MB of RAM** and dropping frames during blur transitions. **Aerial Glass** is written from scratch in pure **C99 + SDL2 + OpenGL ES 2.0** and tuned specifically for LG TV **PowerVR B-Series TBDR** GPUs:

- **Locked `60.0 FPS`** with zero dropped frames (`16.67 ms` average frame time)
- **`13.5 MB` RAM** (`VmRSS`) and **`~2.1%` total CPU** on a 4-core SoC
- **Zero root required** — installs cleanly through official LG Developer Mode

---

## Screenshots

| Orbital Horizon (Netflix focused) | Icelandic Cliffs (YouTube focused) |
| :---: | :---: |
| <img src="docs/images/hero_earth.jpg" alt="Orbital Horizon scene" width="100%" /> | <img src="docs/images/hero_iceland.jpg" alt="Icelandic Cliffs scene" width="100%" /> |

| More Apps Vault (hidden drawer) | Add / Edit Hidden Apps Catalog |
| :---: | :---: |
| <img src="docs/images/more_apps_vault.jpg" alt="More Apps vault modal" width="100%" /> | <img src="docs/images/manage_catalog.jpg" alt="Manage hidden apps catalog" width="100%" /> |

---

## Highlights

- **Analytical SDF Frosted Depth Clock** — Crisp sub-pixel contours at any curve or angle via `stb_truetype` Signed Distance Fields, sitting *behind* pixel-locked foreground mountain/horizon cutouts.
- **Per-Digit Swiss-Watch Minute Morph** — Only the digits that change smoothly glide and crossfade over `0.35s` when the minute ticks over.
- **Optical Clock Depth Parallax** — The frosted clock glides smoothly on its own depth plane as you move across the dock while the foreground cutout stays pixel-locked to the wallpaper.
- **Smoked Liquid Glass Dock** — Real-time dirty-cached Dual-Kawase blur (`160×90 → 80×45 → 160×90`), Nyquist-safe smooth curved rim band, exact Porter-Duff premultiplied compositing, and a **pure brand-hue bezel glint** that tracks the focused icon.
- **Flat 2D Borderless Brand Icons** — 4× supersampled `512×512` POT PNG32 textures with trilinear mipmaps (`YouTube`, `Stremio`, `PS5 / HDMI 1`, `Netflix`, `Settings`).
- **8 Curated Aerial Scenes** — 2×-supersampled 4:4:4 `1920×1080` backdrops with pixel-locked `960×330` depth cutouts and Apple Aerial-style S-curve dissolve transitions (`ease_in_out_cubic` + subtle settle zoom).
- **Hidden "More Apps" Vault** — Keep your dock minimal while keeping extra apps & HDMI inputs one press (`↓`) away.
- **Seamless Launch Handoff & Ambient Gallery Mode** — Soft recede transition when launching an app, and gentle dock dimming after 15s of idle so the landscape takes center stage.
- **Unconditionally Stable Springs** — Exact closed-form analytical critically-damped springs (`expf(-omega * dt)`) that cannot explode or `NaN` even after heavy frame hitches.

---

## Real Hardware Benchmarks

Measured live on an **LG 65QNED80TUC** (`1920×1080 @ 60 Hz`, Imagination **PowerVR B-Series BXE-4-32**, OpenGL ES 3.2):

| Metric | Value |
| :--- | :--- |
| **Steady-State Frame Rate** | **`60.0 FPS`** (20/20s locked, 0 dropped frames) |
| **Average Frame Time** | **`16.66 – 16.68 ms`** |
| **Worst Frame Spike (`max`)** | **`17.39 – 18.93 ms`** |
| **CPU Draw Submit (`render`)** | **`0.89 – 1.23 ms`** |
| **CPU Usage (4-core SoC)** | **`~2.1%` total** (`8.5%` of 1 core) |
| **Memory (`VmRSS`)** | **`13.5 MB`** |

*(Live 1Hz telemetry writes up to 60 lines to `/tmp/aerialglass_perf.log` in tmpfs.)*

---

## Remote Controls

| Button | Action |
| :--- | :--- |
| `←` / `→` | Switch focused dock app |
| `OK` / `Enter` | Launch focused app |
| `↑` / `CH+` | Next aerial scene |
| `CH-` | Previous aerial scene |
| `↓` / `Yellow` | Open **More Apps** vault drawer |
| `Back` | Close modal / exit launcher |

> **Tip:** Open Aerial Glass once on your TV, then **long-press `1`** on the LG Magic Remote to bind it as a 1-button Quick Access shortcut from anywhere.

---

## Installation

### Option A — Sideload Prebuilt `.ipk` (Recommended)

1. Install **Developer Mode** from the LG Content Store, sign in, and turn **Dev Mode Status** + **Key Server** ON.
2. Download `com.aerialglass.home_3.4.7_arm.ipk` (and optional `.sha256`) from [**Releases**](https://github.com/baba2077/aerial-glass-webos/releases/latest).
3. Install using either:
   - **[webOS Dev Manager](https://github.com/webosbrew/dev-manager-desktop)** → *Apps* → *Install* → pick the `.ipk`, **or**
   - **LG webOS CLI (`ares-install`)**:
     ```bash
     ares-install --device <your-tv-name> com.aerialglass.home_3.4.7_arm.ipk
     ```

### Option B — Build from Source

#### Local Desktop Preview (macOS)
Requires `sdl2` (`brew install sdl2`):
```bash
git clone https://github.com/baba2077/aerial-glass-webos.git
cd aerial-glass-webos
make mac
./build/aerialglass-mac
```

To run the automated screenshot + GPU benchmark + spring stability stress test:
```bash
./build/aerialglass-mac --test-screenshots ./shots
```

#### Cross-Compile & Deploy to LG webOS (ARMv7)
Requires the [`webosbrew/native-toolchain`](https://github.com/webosbrew/native-toolchain) ARM softfp SDK at `~/.local/webos-sdk` (or pass `SDK_ROOT=/path/to/sdk`) and `ares-package`:
```bash
make ipk
TV_IP=192.168.1.50 TV_KEY=~/.ssh/webos_dev_key ./scripts/deploy.sh --launch
```

### Optional Companion Scripts (`scripts/companion/`)

Optional macOS automation helpers (configured via environment variables — no hardcoded IPs or paths):

- **`ssap-watcher.py`** — Watches LG SSAP over TLS and launches Aerial Glass on TV power-on (while preserving HDMI/CEC wakes such as PS5):
  ```bash
  TV_IP=192.168.1.50 python3 scripts/companion/ssap-watcher.py
  ```
- **`auto-update-apps.py`** — Checks GitHub releases (and optional manifests) for sideloaded webOS apps and installs updates when idle (`STREMIO_GITHUB_LATEST_URL` overrides the default Stremio Origin repo):
  ```bash
  TV_IP=192.168.1.50 python3 scripts/companion/auto-update-apps.py --dry-run
  ```
- **`renew-devmode.sh`** — Renews LG Developer Mode session token stored in `~/.config/lg-aerial-glass/devmode_token` (`TV_DEVICE` defaults to `lgtv`):
  ```bash
  TV_DEVICE=lgtv ./scripts/companion/renew-devmode.sh
  ```

---

## Customization

- **Dock apps & order:** Edit `AG_CORE_APPS` in [`src/state.c`](src/state.c) (and update `AG_CORE_COUNT` / `AG_DOCK_W` in [`src/state.h`](src/state.h) if changing the number of dock icons).
- **Hidden vault catalog:** Edit `AG_CATALOG` in [`src/state.c`](src/state.c).
- **Wallpapers & depth cutouts:** Replace `assets/bg_*.jpg` (`1920×1080`) and matching `assets/fg_*.png` (`960×330` RGBA cropped from `(480, fg_top)`) and adjust `clock_top` / `fg_top` in `AG_SCENES` inside [`src/state.c`](src/state.c).
- **Icons:** Drop `512×512` power-of-two transparent PNGs in `assets/` (trilinear mipmaps are generated automatically).

---

## Credits & License

- [`stb_image.h`](third_party/stb_image.h), [`stb_truetype.h`](third_party/stb_truetype.h), and [`stb_image_write.h`](third_party/stb_image_write.h) by Sean Barrett (Public Domain / MIT).
- **Inter** font family by Rasmus Andersson (SIL OFL 1.1).
- Built with the [webosbrew](https://github.com/webosbrew) ARM softfp toolchain.
- Code released under the [MIT License](LICENSE).

> **Note:** Brand logos included in `assets/` are trademarks of their respective owners and are included solely for personal app-launcher shortcut display.
