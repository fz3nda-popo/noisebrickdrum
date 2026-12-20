# NoiseBrick Drum (4CH)

**A 4-channel experimental industrial noise drum machine, polymetric groovebox, and 16-slot pattern chainer** built for the **Anbernic RG35XX Plus** handheld console (Allwinner H700, Knulli OS, SDL 1.2, 640×480).

<img width="640" height="480" alt="noisebrick_tab1_controls" src="https://github.com/user-attachments/assets/21b526ba-62bd-474d-ab84-bb640bbe78b5" />


Evolving from [`fz3nda-popo/noisebrick_2.0`](https://github.com), this project combines zero-allocation real-time digital synthesis, bidirectional reverse envelopes, algorithmic rhythm generation, a 16-slot pattern chain sequencer, and seamless D-Pad 2D navigation across the entire interface.

<img width="640" height="480" alt="noisebrick_tab2_slots" src="https://github.com/user-attachments/assets/f369b2cc-83bb-4ca7-85d9-81aca5b865a5" />



---

## Sound Engine (DSP) Features

* **Audio Pipeline:** `44100 Hz`, `16-bit Stereo`, `512`-sample buffer, zero-allocation real-time synthesis.
* **4 Independent Channels:** `[1:KICK]`, `[2:SNAR]`, `[3:METL]`, `[4:NOIS]`.
* **8 Synthesis Engines (`SRC`):**
  1. `FM-SUB` — Cross-modulated sine oscillator with phase feedback.
  2. `X-MOD` — Dual oscillators in cross-FM/AM modulation with nonlinear phase shift.
  3. `MTL-6` — Bank of 6 inharmonic metallic oscillators with frequency drift.
  4. `CHAOS` — Logistic chaos attractor (\(x = r \cdot x \cdot (1 - x)\)) for crackles, screeches, and plasma textures.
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

## Interface Layout (2 Lower Tabs)

1. **`1. ALL 16 CONTROLS` (`2×8` grid):** All 16 channel parameters on a single screen in two symmetrical rows of 8 compact controls (matching the top reverb size):
   * **Row 1:** `SRC` (selector), `PITCH`, `SHAPE`, `DECAY`, `DIST` (selector), `DRIVE`, `CUTOF`, `RES`.
   * **Row 2:** `LEN`, `ALGO` (selector), `RATCH` (selector), `REV.S`, `PERLN`, `R.SND`, `PAN`, `VOL`.
   * Discrete selector boxes (`SRC`, `DIST`, `ALGO`, `RATCH`, and `FLT MODE` in the reverb section) step one item per press without rapid auto-scroll when held.
2. **`2. PATTERN SLOTS (16)` (`4×4` grid + action bar):** 16 in-project pattern slots (`M01..M16`) with live step/repeat progress bars:
   * Moving the D-Pad moves the white navigation cursor without changing the selected target slot; pressing **`A`** locks the active slot and triggers/creates it.
   * **Orange border:** currently playing slot. **White border:** D-Pad cursor.
   * **Action bar:** `COPY`, `PASTE`, `NEW` (empty pattern), `CLEAR` (two-step confirmation), `REPS:x1..x16` (bars per slot in chain mode), and `LOOP:ON / LOOP:OFF` (`LOOP:ON` loops the active slot continuously; `LOOP:OFF` plays through all occupied slots sequentially on `Start`).

---

## Sequencer & Built-in Genre Presets

* **5 Built-in Factory Grooves (Out of the Box):**
  * **`P01 [ELECTRO]`** (`128 BPM`) — Industrial electro groove with a 13-step polymetric metallic percussion line.
  * **`P02 [DNB]`** (`172 BPM`) — Fast breakbeat with `x2` ratchets and reverse hits before fills.
  * **`P03 [HIPHOP]`** (`92 BPM`, `SWG 38%`) — Heavy boom-bap groove with deep sub bass and 12-bit crushed snare.
  * **`P04 [JAZZ]`** (`116 BPM`, `SWG 45%`) — Experimental polymetric jazz groove with Karplus-Strong bass and Euclidean percussion.
  * **`P05 [TRIPHOP]`** (`84 BPM`) — Heavy downtempo beat with reverse snares and deep filtered reverb.
* **100 User Preset Banks (`P01..P100`):** Saved to `./presets_drum/preset_XXX.bin`, including all 16 pattern slots `M01..M16` and `LOOP` state. Occupied banks are marked with `*` and ask for overwrite confirmation.
* **Polymetry (`LEN 1..16`):** Independent track lengths per channel.
* **5 Rhythm Algorithms (`ALGO`):** `MAN`, `EUCLID`, `CELL30`, `PERLIN`, `CHAOS`.
* **Glitch Ratchets (`RATCH`):** `x1`, `x2`, `x3`, `x4`, `x8` sub-hits per 16th-note step.
* **Parameter Locks (`P-Locks`):** Per-step pitch offset and buffered Tape Reverse.

---

## Controls (Anbernic RG35XX Plus)

The interface uses **seamless 2D D-Pad navigation** across vertical tiers from top to bottom:
1. **Tier 1:** 4 Master Reverb controls (`REV MIX`, `REV SIZE`, `REV FLT`, `FLT MODE`)
2. **Tier 2:** 16-step Sequencer grid (`01..16`, with smooth auto-repeat when holding Left/Right)
3. **Tier 3:** 2 Tab buttons (`1. ALL 16 CONTROLS` / `2. PATTERN SLOTS (16)`)
4. **Tier 4:** `2×8` channel controls (Tab 1) or `4×4` pattern slots `M01..M16` (Tab 2)
5. **Tier 5 (Tab 2):** Pattern action bar (`COPY`, `PASTE`, `NEW`, `CLEAR`, `REPS`, `LOOP:ON/OFF`)

### Main Navigation & Editing
| Button / Combo | Action |
| :--- | :--- |
| **D-Pad (↑ ↓ ← →)** | Navigate across all UI tiers, steps (smooth hold repeat), tabs, controls, pattern slots, and action buttons |
| **L1 / R1** | Adjust selected knob (smooth auto-repeat when held) or selector (single step per press); in Sequencer: cycle step probability (`100% / 75% / 50% / MUT`); on Tab 2: adjust slot repeats (`x1..x16`) |
| **L2 / R2** | Switch active channel (`CH 1..4`) |
| **A** | In Sequencer: toggle step on/off<br>On Tabs: switch tab<br>On Tab 2 slots: select & play slot (or create new pattern in an empty slot)<br>On Tab 2 action bar: execute `COPY` / `PASTE` / `NEW` / `CLEAR` (press twice) / `REPS` / `LOOP`<br>On Tab 1 controls: manually trigger channel sound |
| **A + Left / Right** | Smoothly turn the selected continuous knob using the D-Pad |
| **B** | Toggle step accent (`ACCENT`) |
| **B + L1 / R1** *(or **B + ← / →**)* | In Sequencer: write step **P-Lock** (pitch shift & Tape Reverse)<br>On Tab 1 controls: fine adjustment (`Fine`) / cycle channel filter mode (`LP/BP/HP`) |
| **X** | `Mute / Unmute` active channel |
| **Y** | Quick-switch lower tab (`1. ALL 16 CONTROLS` \(\leftrightarrow\) `2. PATTERN SLOTS (16)`) |
| **Start** | `Play / Stop` (loops the active slot when `LOOP:ON`, or plays the occupied slot chain from the first filled slot when `LOOP:OFF`) |
| **Menu** | Open / close **System Menu** (Themes, Preset Banks `P01..P100`, WAV Recording, Randomizers, Reset to Default, Exit) |
| **Vol+ / Vol-** | Adjust screen brightness (`/sys/class/backlight`) |

### Performance & System Shortcuts
| Combo | Action |
| :--- | :--- |
| **Hold L1 + R1** | **Live Chaos Hold:** Temporary maximum chaos and glitch ratchets; releasing restores the original pattern |
| **Select + Start** | **Exit application** cleanly back to Knulli (safely finalizing any active WAV recording) |
| **Select + Up / Down** | Adjust **BPM** (`±1` per tap; smooth hold repeat accelerating to `±5`) |
| **Select + Left / Right** | Adjust **SWING** (`±1%` per tap; smooth hold repeat accelerating to `±3%`) |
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
