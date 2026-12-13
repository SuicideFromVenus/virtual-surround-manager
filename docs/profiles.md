# Output profiles

A profile decides what kind of processing is built for a type of playback device. Pick one in the app
(Output Profile card) or from the tray menu. The choice is saved.

## Built-in profiles

| Profile | Chain | What it does |
|---|---|---|
| Headphones | `hrir` | Virtual 5.1/7.1 through the selected HRIR WAV file (the original behavior) |
| External speakers | `speakers` | Surround downmix to stereo, bass-managed widening, softer and later surrounds |
| Speakers with room ambience | `speakers` | External speakers plus a little generated room reverb. Experimental |
| Laptop speakers | `speakers` | Downmix, 120 Hz high-pass, light bass-managed widening, dialogue lift, EQ for clarity |
| Laptop speakers (wide) | `speakers` | Laptop profile plus crosstalk cancellation. Experimental |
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
| `center_db`, `surround_db`, `lfe_db` | `speakers` chain. Level of the center, surround and LFE channels in dB relative to the standard downmix. Range -12 to 12. Raise `center_db` by 2 to 3 to keep dialogue clear on small speakers |
| `widening_crossover_hz` | `speakers` chain. 0 widens the whole spectrum. Above 0 only the side signal above this frequency is widened, which keeps bass and the center image intact. Range 50 to 1000, 250 is a good start. The transition is gradual, about an octave |
| `surround_lowpass_hz` | `speakers` chain. 0 = off. Rolls off the highs of the surround channels before they are folded down, rear sounds are naturally duller. Range 1000 to 20000 |
| `surround_delay_ms` | `speakers` chain. 0 = off. Delays the surround channels, a depth cue. Range 0 to 30, 5 to 15 is typical |
| `crosstalk` | `speakers` chain. 0 = off. Strength of crosstalk cancellation, range 0 to 0.7. See below |
| `crosstalk_delay_us` | `speakers` chain. Extra travel time to the far ear in microseconds. Range 50 to 800, default 250 |
| `ambience` | `speakers` chain. 0 = off. Amount of generated room reverb mixed in, range 0 to 1. Around 0.2 to 0.3 is subtle |
| `ambience_decay_ms` | `speakers` chain. Reverb time in ms. Range 50 to 500, default 180 |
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

### Depth and soundstage on speakers

The speakers chain processes in this order: downmix (levels, surround treatment), widening, crosstalk cancellation,
high-pass, EQ, ambience. None of these were tuned with measurements, treat the built-in values as a starting point
and adjust by ear. Everything is off or neutral unless a profile sets it.

- **Bass-managed widening** (`widening_crossover_hz`): widening the whole spectrum thins the center image and hollows out
  the low mids. Limiting it to the highs keeps vocals and bass anchored in the middle.
- **Surround treatment** (`surround_lowpass_hz`, `surround_delay_ms`): a darker, slightly later surround reads as
  further away. Delays of a few milliseconds are not noticeable as a sync problem.
- **Crosstalk cancellation** (`crosstalk`): each speaker also plays the opposite channel inverted and delayed, which
  cancels part of what leaks to the far ear. It can widen the image on closely spaced speakers like a laptop, but only
  for a centered listener at a fixed distance, and it colors the sound. A model of the filter shows the level of
  center content moving by up to about 3 dB between 500 Hz and 4 kHz at `crosstalk` 0.35, and side content moving the
  other way. Lower the value if dialogue sounds hollow. It is a one-stage approximation, a full canceller needs a
  feedback loop that filter chains cannot do.
- **Room ambience** (`ambience`): a short generated reverb, a pre-delay of 12 ms followed by darkened decaying noise that is
  different for each ear. It is written once to `generated/` in the app's data folder. It adds a sense of space but
  too much blurs dialogue, and it costs a little CPU for the convolution.

## Not implemented yet

- Automatic switching when the output device or port changes (for example plugging in headphones), and remembering
  a profile per device. `device_class` is reserved for this
- Crosstalk cancellation for speakers, and bass enhancement through harmonics. Both need plugins that PipeWire's
  built-in filter-chain nodes do not provide
- A compressor or limiter stage. Headroom is handled with a fixed gain instead
