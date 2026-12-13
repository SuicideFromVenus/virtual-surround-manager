# Output profiles

A profile decides what kind of processing is built for a type of playback device. Pick one in the app
(Output Profile card) or from the tray menu. The choice is saved.

## Built-in profiles

| Profile | Chain | What it does |
|---|---|---|
| Headphones | `hrir` | Virtual 5.1/7.1 through the selected HRIR WAV file (the original behavior) |
| External speakers | `speakers` | Surround downmix to stereo, mid/side widening |
| Laptop speakers | `speakers` | Downmix, 120 Hz high-pass, light widening, EQ for clarity |
| Handheld speakers | `speakers` | Downmix, 200 Hz high-pass, stronger widening, presence EQ |

Why speakers do not use HRIRs: HRIR convolution assumes the left channel only reaches the left ear. With speakers
both ears hear both channels, so the effect collapses or sounds phasey. The speaker chain widens the stereo image
instead.

The laptop and handheld EQ curves are generic starting points, not measurements of any specific device. Tune them
for yours.

## Custom profiles

Put a `.json` file in the profiles folder (the "Open folder" button on the Output Profile card opens it,
usually `~/.local/share/virtual-surround-manager/profiles`), then press Reload. The file name (without `.json`)
is the profile id. A file with the same id as a built-in profile replaces it.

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
        { "type": "peaking", "freq": 250, "q": 1.0, "gain_db": -3 },
        { "type": "highshelf", "freq": 8000, "q": 0.7, "gain_db": 2 }
    ]
}
```

| Field | Meaning |
|---|---|
| `name` | Required. Shown in the UI |
| `chain` | Required. `hrir` or `speakers` |
| `description` | Text shown below the selector |
| `device_class` | `headphones`, `speakers`, `laptop` or `handheld`. Reserved for automatic device detection |
| `channels` | `5.1` or `7.1`. Empty uses the global setting |
| `hrir` | `hrir` chain only. HRIR file name to always use. Empty uses the selection in the UI |
| `highpass_hz` | `speakers` chain. 0 disables. Range 20 to 1000 |
| `widening` | `speakers` chain. 1 = unchanged, 0 = mono, above 1 = wider. Range 0 to 2.5 |
| `headroom_db` | `speakers` chain. Gain applied while downmixing so EQ boosts do not clip. Range -24 to 6 |
| `eq` | Biquad bands applied to both channels, in order. Types: `peaking`, `lowshelf`, `highshelf`, `lowpass`, `highpass`, `notch`. `gain_db` is ignored for filter types without gain |
| `eq_file` | `speakers` or `hrir` chain. Name of an Equalizer APO / AutoEq `ParametricEQ.txt` file in the same folder. Its filters are added after the `eq` bands, up to 16 of them. A `Preamp` line is added to `headroom_db` (speakers chain only) |

Invalid files are skipped and the reason is shown as an error in the app. Values outside the ranges above still load and
are clamped, and the app tells you which ones so a typo does not go unnoticed.

### Using a measured EQ (AutoEq / Equalizer APO)

Put the exported text file next to the profile and point to it:

```json
{
    "name": "My laptop (AutoEq)",
    "chain": "speakers",
    "highpass_hz": 150,
    "eq_file": "my-laptop ParametricEQ.txt"
}
```

Supported filter types are `PK`, `LS`/`LSC`, `HS`/`HSC`, `LP`/`LPQ`, `HP`/`HPQ` and `NO`. Filters marked `OFF` are skipped.
Anything that cannot be read is skipped with a message, the rest of the file still loads.

## Not implemented yet

- Automatic switching when the output device or port changes (for example plugging in headphones), and remembering
  a profile per device. `device_class` is reserved for this
- Crosstalk cancellation for speakers, and bass enhancement through harmonics. Both need plugins that PipeWire's
  built-in filter-chain nodes do not provide
- A compressor or limiter stage. Headroom is handled with a fixed gain instead
