<h1 align="center">
  <img src="src/assets/icons/de.berny23.virtual_surround_manager.svg" alt="Virtual Surround icon" width="140" height="140"/>
  <br>
  Virtual Surround Manager
  <br>
  <sub>Output Profiles Fork</sub>
</h1>

<p align="center">
  <strong>3D sound on Linux, for headphones <em>and</em> speakers.</strong>
</p>

<p align="center">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-blue?style=for-the-badge" alt="MIT License"/></a>
  <img src="https://img.shields.io/badge/version-1.3.1-success?style=for-the-badge" alt="Version 1.3.1"/>
  <img src="https://img.shields.io/badge/platform-Linux-FCC624?style=for-the-badge&logo=linux&logoColor=black" alt="Platform: Linux"/>
  <img src="https://img.shields.io/badge/audio-PipeWire-6D4AFF?style=for-the-badge" alt="PipeWire"/>
  <a href="https://terra.fyralabs.com"><img src="https://img.shields.io/badge/packaged%20on-Terra-3C6EB4?style=for-the-badge&logo=fedora&logoColor=white" alt="Packaged on Terra"/></a>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=cplusplus&logoColor=white" alt="C++20"/>
  <img src="https://img.shields.io/badge/Qt-6-41CD52?style=flat-square&logo=qt&logoColor=white" alt="Qt 6"/>
  <img src="https://img.shields.io/badge/KDE-Kirigami%206-1D99F3?style=flat-square&logo=kde&logoColor=white" alt="KDE Kirigami 6"/>
  <img src="https://img.shields.io/badge/build-CMake%20%2B%20Ninja-064F8C?style=flat-square&logo=cmake&logoColor=white" alt="CMake + Ninja"/>
  <img src="https://img.shields.io/badge/i18n-EN%20%7C%20DE%20%7C%20FR%20%7C%20IT%20%7C%20RU%20%7C%20zh__CN-orange?style=flat-square" alt="Languages"/>
  <img src="https://img.shields.io/badge/PRs-welcome-brightgreen?style=flat-square" alt="PRs welcome"/>
  <img src="https://img.shields.io/badge/fork%20of-Berny23%2Fvirtual--surround--manager-lightgrey?style=flat-square&logo=github" alt="Fork of Berny23/virtual-surround-manager"/>
</p>

---

## 🎉 Now available on Terra!

This fork is now **officially packaged on [Terra](https://terra.fyralabs.com)**, the community repository for Fedora and Ultramarine Linux. That means Fedora users no longer need to build from source: one `dnf install` and you're done, and Terra keeps you up to date from there.

```bash
sudo dnf install virtual-surround-manager
```

First time using Terra? [Jump to the setup steps](#fedora--ultramarine-terra).

A huge thank you to the Fyra Labs and Terra maintainers for making this happen. 💙

---

## What is this?

[Virtual Surround Manager](https://github.com/Berny23/virtual-surround-manager) turns real 5.1/7.1 game and media audio into convincing 3D sound using HRIR WAV files (the same idea as **HeSuVi** on Windows). It talks to the **PipeWire C API** directly, so there are no config files to edit and no services to restart.

Upstream does one thing very well: **headphones**. This fork keeps all of that and adds the rest of your devices.

## What this fork adds

> Upstream's HRIR convolution only makes sense when each ear hears one channel. On speakers, both ears hear both channels and the effect collapses into phasey mush. So instead of forcing one chain onto everything, this fork lets you pick a **profile** per kind of playback device.

### 🎚️ Output profiles

| Profile | Chain | What it does |
|---|---|---|
| 🎧 **Headphones** | `hrir` | The original behavior. Virtual 5.1/7.1 through your chosen HRIR WAV |
| 🔊 **External speakers** | `speakers` | Surround downmix to stereo with mid/side widening |
| 💻 **Laptop speakers** | `speakers` | Downmix, 120 Hz high-pass, light widening, EQ for clarity |
| 🎮 **Handheld speakers** | `speakers` | Downmix, 200 Hz high-pass, stronger widening, presence EQ |

The laptop and handheld EQ curves are generic starting points, not measurements of any specific device. Tune them for yours.

### 🧩 Custom JSON profiles

Drop a `.json` file in the profiles folder (usually `~/.local/share/virtual-surround-manager/profiles`), hit **Reload**, done. The file name is the profile id, and reusing a built-in id overrides it.

```json
{
    "name": "My ThinkPad",
    "description": "Tuned by ear.",
    "device_class": "laptop",
    "chain": "speakers",
    "channels": "7.1",
    "highpass_hz": 150,
    "widening": 1.3,
    "headroom_db": -4,
    "eq": [
        { "type": "peaking",   "freq": 250,  "q": 1.0, "gain_db": -3 },
        { "type": "highshelf", "freq": 8000, "q": 0.7, "gain_db": 2 }
    ]
}
```

Supported EQ bands: `peaking`, `lowshelf`, `highshelf`, `lowpass`, `highpass`, `notch`. Invalid files are skipped and the reason shows up as an error in the app. Full field reference in [docs/profiles.md](docs/profiles.md).

### 🏗️ New filter-graph builder

The PipeWire filter-chain is no longer a hardcoded blob. A dedicated `graph_builder` generates it per profile:

- HRIR convolver graphs for 5.1 and 7.1 (shared convolver for center and sub in 5.1)
- Speaker chain: downmix → optional high-pass → mid/side widening → biquad EQ
- Gain and range clamping on every parameter, so a bad profile can't blow up your ears
- Locale-independent number formatting, so decimal commas don't break PipeWire's JSON parser

### 🖥️ Redesigned UI

- **Status banner** with a big on/off switch. The icon badge shows what you're currently set up for
- **Profile tiles** with per-device icons (headphones, speakers, laptop, gamepad)
- **Signal path view** showing exactly what happens to your audio, from app to output
- **Tips sheet** so one-time help doesn't eat screen space
- HRIR selection only matters (and only shows up) for profiles that use it
- Resizable window with sensible minimum size

### 🧭 System tray

A new **Output profile** submenu in the tray icon lets you switch profiles without opening the window. The selection is saved and stays in sync with the main UI.

### 📦 One-command installer

`install.sh` builds and installs from source on **Arch, Debian/Ubuntu and Fedora** (and derivatives):

- Detects your distro and installs the right build dependencies
- Checks CMake version and fetches a newer one if needed
- Builds Kirigami Addons from source if your distro doesn't package it
- Spinner UI, full log file, `--user` installs with no root for the install step
- Clean `--uninstall` using a saved install manifest

```bash
./install.sh            # system-wide to /usr/local
./install.sh --user     # to ~/.local
./install.sh --uninstall
./install.sh --help     # all options
```

## Features (inherited from upstream)

- Enable or disable seamlessly, without changing your default device
- Drop in your own **HRIR WAV files** as presets, same as **HeSuVi**
- Optional **system tray icon** for running in the background
- Compatible with **EasyEffects** (and most similar apps)
- Written entirely with the **PipeWire C API**
- Available in English, German, French, Italian, Russian and Simplified Chinese

## Installation

### Fedora / Ultramarine (Terra)

The easiest way on Fedora and Ultramarine Linux. If you haven't enabled Terra yet, add it once:

```bash
sudo dnf install --repofrompath 'terra,https://repos.fyralabs.com/terra$releasever' \
  --setopt='terra.gpgkey=https://repos.fyralabs.com/terra$releasever/key.asc' \
  terra-release
```

Then install the app:

```bash
sudo dnf install virtual-surround-manager
```

Terra is a rolling repository, so new releases arrive through your normal `dnf upgrade`. Ultramarine users already have Terra enabled and can skip straight to the second command.

### From source (this fork)

```bash
git clone https://github.com/SuicideFromVenus/virtual-surround-manager
cd virtual-surround-manager
./install.sh --user
```

Or build by hand:

```bash
cmake -B build -G Ninja
cmake --build build --config Release
sudo cmake --install build --config Release
```

Arch dependencies:

```bash
sudo pacman -S git ninja libpipewire base-devel extra-cmake-modules cmake kirigami ki18n kcoreaddons breeze kiconthemes qt6-base qt6-declarative qqc2-desktop-style
```

> For Flatpak, AppImage, AUR and third-party packages of the **upstream** release, see the [upstream README](https://github.com/Berny23/virtual-surround-manager#installation).

## Usage

1. Open your game or media player's audio settings and pick **real 7.1 or 5.1 output**. Don't enable any in-game "headphone" or "3D audio" virtualization.
2. Open Virtual Surround Manager and pick the **output profile** that matches what you're listening on.
3. Flip the switch.

Requires PipeWire, which most recent distros ship by default.

### With EasyEffects

- Tick **Enable** for Virtual Surround Manager
- Tick **Exclude** for the actual game/app

Routing looks like this:

```
Game (7.1/5.1) → Virtual Surround Sink (7.1/5.1) → Virtual Surround Source (2ch)
              → EasyEffects Sink (2ch) → your plugins → Output (2ch)
```

Apply your effects on Virtual Surround in EasyEffects, not on the game itself.

## Roadmap

Not implemented yet:

- [ ] Automatic profile switching when the output device or port changes (e.g. plugging in headphones). `device_class` is already in the schema for this
- [ ] Crosstalk cancellation for speakers and harmonic bass enhancement (needs plugins that PipeWire's built-in filter-chain nodes don't provide)
- [ ] Compressor/limiter stage. Headroom is currently handled with a fixed gain

## Acknowledgements

- [Berny23](https://github.com/Berny23/virtual-surround-manager) for the original project this fork builds on
- [Fyra Labs](https://github.com/FyraLabs) and the [Terra](https://terra.fyralabs.com) maintainers for packaging this fork for Fedora and Ultramarine
- [EasyEffects](https://github.com/wwmm/easyeffects) for research on the PipeWire API
- [HeSuVi](https://hesuvi.net) for their awesome collection of HRIR WAV files

## License

[MIT](LICENSE). Original work © 2026 Berny23.
