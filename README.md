# NoiseBrick Drum (4CH)

**A 4-channel experimental industrial noise drum machine and polymetric groovebox** built for the **Anbernic RG35XX Plus** handheld console (Allwinner H700, Knulli OS, SDL 1.2, 640×480).

Evolving from [`fz3nda-popo/noisebrick_2.0`](https://github.com), this project combines zero-allocation real-time digital synthesis, bidirectional reverse envelopes, algorithmic rhythm generation, and seamless D-Pad 2D navigation across the entire interface.

---

## Sound Engine (DSP) Features

* **Audio Pipeline:** `44100 Hz`, `16-bit Stereo`, `512`-sample buffer, zero-allocation real-time synthesis.
* **4 Independent Channels:** `[1:KICK]`, `[2:SNAR]`, `[3:METL]`, `[4:NOIS]`.
* **8 Synthesis Engines (`SRC`):**
  1. `FM-SUB` — Cross-modulated sine oscillator with phase feedback.
  2. `X-MOD` — Dual oscillators in cross-FM/AM modulation with nonlinear phase shift.
  3. `MTL-6` — Bank of 6 inharmonic metallic oscillators with frequency drift.
  4. `CHAOS` — Logistic chaos attractor (x = r ⋅ x ⋅ (1 - x)) for crackles, screeches, and plasma textures.
  5. `NOI-W` — White noise with adjustable impulse density (Geiger crackle).
  6. `NOI-P` — Pink noise (3-pole filter) with a resonant ping transient.
  7. `COMB` — Noise impulse routed through a feedback delay line (Karplus-Strong).
  8. `GRAN` — Micro-granular self-overwriting buffer.
* **Bidirectional `SHAPE` Envelope (`-100% .. +100%`):**
  * `SHAPE > 0`: Punchy transient click followed by an exponential decay of amplitude, pitch, and filter cutoff.
  * `SHAPE < 0`: Reverse envelope — the sound swells upward and cuts off abruptly at the peak.
  * **Per-Step Buffered Tape Reverse:** Pre-renders the synthesized hit into a micro-buffer (up to `350 ms`) and plays it backward.
* **6 Distortion Modes (`DIST`):** `SOFT` (`tanh` saturation), `HARD` (asymmetric clipping), `FOLD` (multi-stage wavefolder), `BITS` (Bitcrusher), `SRAT` (Sample Rate Reducer), `RING` (ring modulator).
* **Filtering & Space:**
  * Per-channel **12dB/oct State-Variable Filter (`LP` / `BP` / `HP`)** with parameter smoothing.
  * Global stereo reverb (**4 Comb + 2 Allpass filters** with LFO modulation) + **post-reverb SVF (`LP`/`BP`/`HP`)** on the wet tail and a soft master limiter.

---

## Sequencer & Built-in Genre Presets

* **5 Built-in Factory Grooves (Out of the Box):**
  * **`P01 [ELECTRO]`** (`128 BPM`) — Industrial electro groove with a 13-step polymetric metallic percussion line.
  * **`P02 [DNB]`** (`172 BPM`) — Fast breakbeat with `x2` ratchets and reverse hits before fills.
  * **`P03 [HIPHOP]`** (`92 BPM`, `SWG 38%`) — Heavy boom-bap groove with deep sub bass and 12-bit crushed snare.
  * **`P04 [JAZZ]`** (`116 BPM`, `SWG 45%`) — Experimental polymetric jazz groove with Karplus-Strong bass and Euclidean percussion.
  * **`P05 [TRIPHOP]`** (`84 BPM`) — Heavy downtempo beat with reverse snares and deep filtered reverb.
* **100 User Preset Slots (`P01..P100`):** Saved to `./presets_drum/preset_XXX.bin`. Occupied slots are marked with an asterisk **`*`** and feature a two-step overwrite confirmation toast.
* **Polymetry (`LEN 1..16`):** Independent track lengths per channel.
* **5 Rhythm Algorithms (`ALGO`):** `MAN` (manual step entry), `EUCLID` (Euclidean rhythm distribution), `CELL-30` (1D cellular automaton), `PERLIN` (1D Perlin noise generator), `CHAOS` (live stochastic probability & ratchet generator).
* **Glitch Ratchets (`RATCHET`):** `x1`, `x2`, `x3`, `x4`, `x8` sub-hits per 16th-note step.
* **Parameter Locks (`P-Locks`):** Per-step pitch offset and buffered Tape Reverse.

---

## Controls (Anbernic RG35XX Plus)

The interface features **seamless 2D D-Pad navigation** across 4 vertical tiers from top to bottom:
1. **Tier 1:** 4 Master Reverb knobs (`REV MIX`, `REV SIZE`, `REV FLT`, `FLT MODE`)
2. **Tier 2:** 16-step Sequencer grid (`01..16`)
3. **Tier 3:** 2 visual Page Tabs (`[1. SYNTH & DESTROY]` / `[2. RHYTHM & SPACE]`)
4. **Tier 4:** 8 Channel Synth & Rhythm knobs

### Main Navigation & Editing
| Button / Combo | Action |
| :--- | :--- |
| **D-Pad (↑ ↓ ← →)** | Navigate across all 4 UI tiers, steps, page tabs, and knobs |
| **L1 / R1** | Smoothly turn the selected knob (auto-repeats when held) or change step probability (`100% / 75% / 50% / MUT`) |
| **L2 / R2** | Switch active channel (`CH 1..4`) |
| **A** | In Sequencer: Toggle step on/off<br>On Page Tabs: Switch active page<br>On Knobs: Manually trigger channel sound |
| **A + Left / Right** | Smoothly turn the selected knob using the D-Pad (alternative to `L1/R1`) |
| **B** | Toggle step accent (`ACCENT`) |
| **B + L1 / R1** *(or **B + ← / →**)* | In Sequencer: Write step **P-Lock** (pitch shift & Tape Reverse)<br>On Knobs: Fine adjustment (`Fine`) / cycle filter mode (`LP/BP/HP`) |
| **X** | `Mute / Unmute` active channel |
| **Y** | Quick-switch knob page (`Page 1` \(\leftrightarrow\) `Page 2`) |
| **Start** | `Play / Stop` sequencer |
| **Menu** | Open / close **System Menu** (Themes, Presets `P01..P100`, WAV Recording, Randomizers, Reset to Default, Exit) |
| **Vol+ / Vol-** | Adjust screen brightness (`/sys/class/backlight`) |

### Performance & System Shortcuts
| Combo | Action |
| :--- | :--- |
| **Hold L1 + R1** | **Live Chaos Hold:** Temporary maximum chaos and glitch ratchets; releasing restores the original pattern |
| **Select + Start** | **Exit application** cleanly back to Knulli (safely finalizing any active WAV recording) |
| **Select + Up / Down** | Adjust **BPM** (`±1`) |
| **Select + Left / Right** | Adjust **BPM** (`±10`) |
| **Select + A** | Quick-randomize **channel sound only** (keeps rhythm & P-Locks) |
| **Select + Y** | Quick-randomize **full channel** (sound + rhythm) |
| **Select + B** | Quick **Global Chaos Blast** across all 4 channels |
| **Select + X** | Quick start / stop **WAV Recording (`44.1 kHz 16-bit Stereo`)** |

---

## Installation on Knulli (Anbernic RG35XX Plus)

1. Download the **`NoiseBrick_Drum-RG35XXPlus-ARM64`** artifact from the **Actions** tab (or **Releases**).
2. Extract the contents onto your SD card under `/userdata/roms/ports/`:
   ```text
   /userdata/roms/ports/
   ├── NoiseBrick Drum.sh
   └── noisebrick_drum/
       ├── noisebrick_drum
       ├── presets_drum/
       └── records/
