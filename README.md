# Acoustic Space

Acoustic Space lets you hear a mix as it would sound in a specific virtual room, played through that room's speakers and heard from a chosen seat. It's a course project for Acoustics & Psychoacoustics, under the topic "room acoustics (virtual)".

| Part | What it is |
|---|---|
| **Acoustic Space** (VST3 + Standalone) | Loads room presets (it can't edit them). You pick a seat, mute/solo/level the speakers, rotate your head, and use Valhalla-style controls: MIX, PREDELAY, DECAY, LO/HI CUT and DIRECT/EARLY/LATE. The **Player** tab plays an audio file through the room (drag & drop works), A/B-switches Room vs Dry, and renders a file to WAV/FLAC offline. |
| **Room Designer** (app) | Builds and edits rooms, materials, speakers and seats. Shows material frequency-response curves and physical models, plus analysis plots for the paper. Includes live audition. Saved rooms appear in the plugin. |
| **roomcli** | A command-line tool that renders figures, CSVs, IRs and music demos, and measures a real room with a sine sweep. |

## Build, test and install
```
scripts\dev.bat                      menu for everything below
scripts\build.ps1                    configure + Release build (VS 2022 Build Tools, CMake)
scripts\build.ps1 -Test              + core tests, plugin smoke test, music demos -> output\
scripts\install-vst3.ps1             copies the plugin to C:\Program Files\Common Files\VST3
```
- **JUCE** is the local copy in `ThirdParty/JUCE` (8.0.6). Nothing is downloaded. It is not in the repository; on a fresh clone, put a JUCE 8 checkout there (`git clone --branch 8.0.6 --depth 1 https://github.com/juce-framework/JUCE ThirdParty/JUCE`) or pass `-DJUCE_DIR=...`.
- **Test music:** the music-demo test runs only if `test_music.mp3` is in the repository root. It is not committed.
- **Installer:** it copies into the existing plugin folder instead of deleting it first, and asks for administrator rights only if it needs them. Close your DAW first.

**Program locations**
- Room Designer: `build\vs2022\designer\AcousticSpaceDesigner_artefacts\Release\Acoustic Space Designer.exe`
- Plugin Standalone: `build\vs2022\plugin\AcousticSpace_artefacts\Release\Standalone\Acoustic Space.exe`

## Music demos and analysis (`output\`)
`ctest` (or `roomcli demo`) renders `test_music.mp3` through every factory room and every seat, using the binaural receiver; listen on headphones.

- **Audio:** `output\<NN - Room>\<seat> (binaural).flac`, plus `00 - Dry reference.flac`, an `index.csv` (T20 and Schroeder frequency per seat) and a README.
- **Analysis per seat:** `<seat> - analysis.png` compares the dry music with the room version:
  - spectrograms (dry, room, and the difference),
  - octave-band power over time at 125 Hz and 2 kHz,
  - long-term spectrum,
  - tonal change per octave,
  - how much of the music's envelope modulation survives, plus STI from the IR.
- **All seats:** `00 - Summary.png` and `analysis.csv`.
- **Length:** 60 s excerpts by default. Use `--seconds 0` for the full track, `--segment 20 --segment-len 10` to pick the spectrogram window, `--only "Room"` for one room.

## Factory rooms
- **Recording Studio:** properly treated, with broadband panels on air gaps, a deep back-wall absorber and corner bass traps (Delany–Bazley model materials).
- **Small Car**
- **Compact MPV:** validation room, with measured car data.
- **Living Room**
- **Tiled Bathroom:** tile to 1.2 m with drywall above, tub, vanity, toilet, door and towels; rings for about 0.9 s.
- **Lab Room:** validation room, with measured materials.
- **Classroom (Ryder 237)** and **Classroom (Ryder 237, 75% occupied):** built from measured dimensions: 30 × 20 ft, 108 in drop ceiling, thin carpet on the slab, a window band with a 9 in reveal, a column in the back wall, chalkboard and pull-down screen, two JBL speakers above the screen, 12 tables in 4 rows, 36 chairs scattered a little, a piano, a teacher table, a recessed back door and a flush side door. The occupied version seats 26 students (box bodies) plus the listener, so 27 of 36 chairs are taken.
- **Foam-Treated Room (no bass traps):** the old studio, kept as the "foam doesn't stop bass" example.
- **Bedroom (desk setup):** a fully furnished bedroom traced from a hand-drawn plan (`room_pic.png`): L-shaped floor plan with doors, bed, rug, clothes rack and closet, washer/dryer, mini fridge, desk with two angled monitors and desktop speakers. Five seats, including the desk chair.

The 3D view shows the room's width × depth × height and its volume.

**Units:** lengths are shown in feet and inches by default. Switch to metres with **Settings → Units** in the Designer, or the **ft / m** button in the plugin's 3D view; the choice is shared. Typed lengths may carry their own unit (`12'6"`, `150 in`, `3.2 m`, `45 cm`). Room files are always stored in metres.

User rooms are `.room` JSON files in `%APPDATA%\Prototype Audio\Acoustic Space\Rooms\`. Each file embeds the materials it uses.

## How the simulation works
- **Early reflections:** image sources, summed coherently so interference effects come out naturally. Rectangular rooms use the Allen & Berkley lattice; other shapes use Borish's method with occlusion checks.
  - **Detailed rooms:** walls and large furniture faces keep full order 3. Small free-standing faces (under 1 m²) get a lower order, and the ray tracer picks up whatever the image sources leave out.
  - **Small reflectors:** a free-standing object smaller than the Fresnel zone reflects less bass (Rindel 1986: −3 dB/octave per dimension below f_g = c·a*/(2L²)). This can be switched off in the Designer.
- **Late reverb:** stochastic ray tracing with on–off scattering (Autio et al. 2021), giving octave-band energy over time.
- **Synthesis:**
  - Early paths: per-band buffers with fractional-delay sinc kernels, then a zero-phase octave filterbank.
  - Late reverb: octave-band Gaussian noise matched to the ray energy (Ewert et al. 2025).
- **Receivers:** binaural spherical-head model (Brown & Duda 1998), ORTF mic pair, or omni.
- **Speakers:** piston directivity, LR4 crossovers or a vented/sealed box roll-off, gain, delay and polarity, routed L/R/Mono/Sub into a true-stereo convolution. Don't model a speaker's own cabinet as an obstacle; its baffle is already part of the directivity (the simulator warns about this).
- **Analysis:**
  - Decay times: T20, T30, EDT, compared with Sabine and Eyring predictions.
  - Clarity: C80, D50.
  - Echo density, room modes and Schroeder frequency.
  - Error in JND units against measured reference data.

The physics core (`core/`) is plain C++20 with no JUCE dependency. `tests\RoomCoreTests` checks it against analytic results:
- received energy falls as 1/r²,
- reverb time matches Eyring,
- the wall notch lands at c/(4d),
- interaural time difference ≈ 0.61 ms,
- the filterbank recombines to exactly 1.

## Checking a room against the real one
```
roomcli paths "Bedroom (desk setup)" --seat 1       direct sound per speaker (delay, ITD, ILD) + strongest reflections
roomcli sweep --out sweep.wav                       34 s test signal: left speaker, right speaker, both
roomcli measure rec.wav --preset "Bedroom (desk setup)" --seat 1
```
1. Put a microphone (phone, USB or measurement mic) where your head would be, at ear height. Switch off the AC and fans.
2. Record (WAV/FLAC, no noise suppression or auto gain), play `sweep.wav` through the speakers at a normal, fairly loud level, and stop a few seconds after it ends.
3. `measure` deconvolves the recording into three impulse responses and prints measured vs simulated T20, EDT, C50 and C80 per octave, plus the left/right arrival-time difference. It writes `measurement/` (IRs, CSVs); `python scripts/paper_figures.py` then adds `fig14_measured_vs_simulated`.

## Coordinates
- +X = right, +Y = forward, +Z = up, in metres.
- Azimuth is measured counter-clockwise from straight ahead, so +90° = left. This matches D'Andrea Fonseca et al.'s table.

## Status
- **Pass 1 (done):** engine, plugin, Designer shell (inspector, Materials/Analysis/Audition tabs) and tests.
- **Follow-up (done):**
  - plugin Player tab and offline render,
  - Designer window fits laptop screens,
  - dimension readout in the 3D view,
  - dry/wet analysis figures,
  - late-tail level calibration fix,
  - new and updated rooms,
  - coaxial speaker directivity.
- **Pass 2 (next):** in-app modeling tools.
  - Editing: move gizmo, push/pull faces, vertex drag, face split, mirror, undo/redo.
  - Creating geometry: primitives and floor-plan extrude.

## Known limitations
- **Low frequencies:** below the Schroeder frequency (about 200–350 Hz in cars) the room behaves modally, and geometrical acoustics is only an approximation. A low-frequency wave solver (FDTD) is a planned extension.
- **Car trim materials:** these are estimates. Handbook values are marked "verify".
- **Tube data:** normal-incidence measurements are used as-is in the simulation and flagged.
- **No diffraction around edges or transmission through walls and doors.** A seat around a corner from the speakers gets only reflected and scattered sound, and a closed door is treated as a solid wall.
- **Objects much smaller than a wavelength:** cables, a keyboard or a lamp have no audible effect, so they are left out. The ray tracer still treats small objects as full-size reflectors at low frequencies.

See `docs/PAPER_NOTES.md` for the experiments, results and references.
