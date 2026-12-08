# Paper notes: material for the 5-page essay

These are working notes: what the software can show, the numbers it produced in pass 1, and how to regenerate each figure.

- **Regenerating:** run `scripts\dev.bat` and choose option 7, or run the `roomcli` commands shown in each section.
- **Figure outputs** land in `figures\`.
- **Paper figures:** run `python scripts/paper_figures.py` (add `--regen` to re-simulate, or `--no-titles` for caption-only versions). It writes the matplotlib figures to `figures/paper/` as vector PDF (for the paper) and 300 dpi PNG (for slides), plus suggested captions in `figures/paper/CAPTIONS.md`. Every figure is drawn from simulator output (`roomcli render/materials/sbir` at Normal quality) except fig11 (the before/after table in section 7) and fig15 (the filter-truncation bug, computed with SciPy). fig14 (measured vs simulated) appears once `roomcli measure` has written `measurement/` (section 11).
- **Interactive versions** of every plot are in the Room Designer's Analysis and Materials tabs, each with PNG/CSV export.

## Suggested structure
Required length: about 2 pages of literature review and about 3 pages on the applied work.

- **Literature (3 peer-reviewed sources):**
  1. Ewert et al. 2025: efficient diffuse-reflection rendering for geometrical-acoustics room simulation.
  2. Autio, Vardaxis & Bard Hagberg 2021: scattering algorithms and validation against a real room.
  3. One materials paper, either Smardzewski et al. 2015 (wood) or Merli et al. 2023 (gypsum plaster).
  - Supporting source: D'Andrea Fonseca et al. 2021, an IEEE I3DA conference paper (car cabin measurements). Use it for validation data, and check with the instructor whether it counts as one of the three.
- **Applied work:** the simulator (image sources + ray tracing + binaural rendering), the materials study, and the validation experiments below.

## 1. How much sound does each material reflect? (`roomcli materials`)
**Outputs**
- `figures/materials_bands.csv`: every library material with its octave-band absorption α. Extrapolated bands are marked `*`. Each row also carries the method, incidence and DOI.
- `figures/material_curves.csv`: α(f) interpolated at 1/12 octave, for plotting.
- Designer, Materials tab: the reflection-loss view plots 10·log10(1 − α) in dB, and the reflected-energy view plots (1 − α) in %.

**Talking points**
- **Gypsum plaster is a near-perfect reflector:** α ≈ 0.03–0.09 from 125 Hz to 4 kHz (Merli et al. 2023, SAA 0.06). That means about 95 % of the energy comes back.
  - Mineral fillers (sand, cement) create an absorption peak of about 0.26 near 900–1000 Hz.
  - Bio fibres (palm petiole) raise high-frequency absorption, reaching 0.50 at 5 kHz.
- **Wood panels:** plain MDF/OSB/plywood reflect (α < 0.15). Porous, low-density boards such as tube particle board T17 absorb mid frequencies, peaking at α 0.64 at 1 kHz (Smardzewski et al. 2015).
- **Incidence caveat:** tube data is normal incidence, while room-calibrated data (Autio et al.) is random incidence. Normal-incidence α of porous layers usually understates room absorption. The software flags normal-incidence data in the library.

**Physical model vs measurement (Smardzewski Eqs. 4–13, T17: 220 kg/m³, 28 mm)**
The model uses an Attenborough-type layer (porosity from density, flow resistivity from Bies & Hansen).

| | 125 | 250 | 500 | 1k | 2k | 4k |
|---|---|---|---|---|---|---|
| model α (normal) | 0.01 | 0.05 | 0.18 | 0.50 | 0.89 | 0.95 |
| measured α | 0.06 | 0.24 | 0.56 | 0.64 | 0.50 | 0.36 |

- **Finding:** the density-only porous model gets the trend wrong. It under-predicts low and mid frequencies and over-predicts high frequencies.
- This **reproduces the paper's own conclusion** that the model differs significantly from measurement at 125 Hz–1 kHz. Wood panels are not rigid-frame fibrous absorbers: frame vibration and surface perforation matter.
- **Contrast:** Delany–Bazley curves for genuinely fibrous layers behave as expected (`model_curves.csv`).

## 2. Reverberation: Sabine vs Eyring vs simulated (`roomcli render <preset>`)
Values are T20 at 1 kHz from the synthesized omni IR, Draft quality.

| Room | V (m³) | Sim T20 | Eyring | Sabine | Comment |
|---|---|---|---|---|---|
| Tiled bathroom | 12 | 2.30 s | 2.29 s | 2.32 s | diffuse, reflective: all agree |
| Lab room (Autio case A materials) | 95 | 2.53 s | 2.52 s | 2.57 s | diffuse, reflective: all agree |
| Treated studio | 90 | 0.06 s | 0.083 s | 0.153 s | Sabine fails when α̅ is large; Eyring is closer |
| Studio, 125 Hz band | 90 | 0.83 s | 0.61 s | 0.67 s | foam does not absorb bass: rooms "boom" |
| Living room | 77 | 0.89 s | 0.53 s | 0.57 s | non-uniform absorption (rug, sofa, glass): non-diffuse |

**Talking points**
- Sabine assumes small absorption.
- Eyring assumes a diffuse field.
- Ray tracing captures non-uniform absorption and geometry, which both formulas miss.

## 3. Car cabin validation (D'Andrea Fonseca et al. 2021, Fig. 12)
**Setup**
- Preset "Compact MPV (validation)": the four door speakers are placed from the paper's Table II (az/el/radius relative to the driver's head). The trunk is open, which gives about 3.7 m of interior length.
- Reference: the measured T20 (1/3-octave data averaged to octave bands) is stored in the preset. The Designer's RT60 view and metrics table show the error in JND units, with 1 JND = 5 % of T (ISO 3382-1), as in Autio et al. Eq. 3.

**Result, driver seat, Draft quality**

| band | 250 | 500 | 1k | 2k | 4k | 8k |
|---|---|---|---|---|---|---|
| measured T20 (s) | 0.135 | 0.084 | 0.072 | 0.067 | 0.063 | 0.057 |
| simulated T20 (s) | 0.143 | 0.094 | 0.073 | 0.081 | 0.076 | 0.061 |
| error (JND) | 1.1 | 2.4 | 0.4 | 4.0 | 4.2 | 1.4 |

**Calibration story** (Autio et al. found that scattering values must be tuned per algorithm):
- **Before:** the first run used smooth-surface scattering for the car trim (s ≈ 0.05–0.25). It over-predicted T20 by 15–22 JND at 500 Hz–4 kHz (e.g. 1 kHz: 0.135 s vs 0.072 s).
- **Cause:** a flat-faced cabin model leaves out curvature, armrests, handles and gaps, so sound flutters between the parallel hard door and window panels.
- **After:** giving the trim the clutter/furniture scattering profile (0.1→0.6) brought every octave within about 4 JND.
- **Reproduce:** `roomcli render "Compact MPV (validation)" --scattering 0.05|0.3|0.6`.

**Limitations**
- The Schroeder frequency is about 210–350 Hz in a car (the paper says 350 Hz), so geometrical acoustics is only an approximation below that.
- The paper measured cabin modes near 46 and 170 Hz. Matching them is the target for the planned low-frequency (FDTD) extension.
- The car trim absorption values are estimates. No published data was found, which a reviewer should know.

## 4. Subwoofer near a wall: constructive/destructive interference (`roomcli sbir`)
**A) Half-space: one rigid wall, raw omni driver at distance d, listener 3 m in front**

| d (m) | predicted 1st notch c/(4d) | simulated notch | LF boundary gain (theory) |
|---|---|---|---|
| 0.15 | 572 Hz | 570 Hz | +5.6 dB (+5.6) |
| 0.30 | 286 Hz | 285 Hz | +5.2 dB (+5.3) |
| 0.60 | 143 Hz | 144 Hz | +4.5 dB (+4.7) |
| 1.00 | 86 Hz | 86 Hz | +3.5 dB (+4.1) |
| 1.50 | 57 Hz | 57 Hz | +2.3 dB (+3.5) |

**Physics**
- The wall reflection travels 2d further than the direct sound.
- **Constructive:** at low frequency (λ ≫ d) it arrives in phase, so the level goes up. At the source itself this is a doubling of the radiated power, the Allison boundary effect.
- **Destructive:** at f = c/(4d), the extra distance is λ/2, so the reflection arrives out of phase.
- **Why the measured LF gain sits slightly under theory:** the theory value assumes f → 0, while the 20 Hz analysis point is not quite that low for large d.

**Sine vs white noise**
- A sine sits at one point on this response curve, so it gets a single gain or null. Its level changes dramatically as the sub moves.
- White noise covers every frequency at once, so you hear the whole comb filter as tonal colouration, with almost no change in overall level.
- The Designer's Audition tab plays both, with a Bypass A/B toggle.

**B) Studio:** with the other five walls present, the notch frequencies shift. For small d they land about 35 % higher, because the listener is off-axis and the path difference is less than 2d. Room modes also add their own peaks and dips (`figures/sbir_studio_sub_distance.csv`).

## 5. Late reverberation rendering (Ewert et al. 2025)
**What the synthesizer does**
- The late tail is octave-band **Gaussian noise**. Its energy is matched per 1 ms to the ray-tracing histogram.
- Ewert et al. found that a time-varying Poisson impulse train sounds too sparse, while Gaussian noise matches measured echo density.
- The Designer's Echo density view shows the normalised echo density (Abel & Huang, 25 ms window): it rises from below 1 (sparse early reflections) to about 1 (diffuse).

**Implementation detail worth a sentence**
- The noise envelope must vary much more slowly than its octave bandwidth. If it doesn't, the modulation leaks strong, long low-frequency reverberation into the higher bands.
- We first measured a 0.7 s "T20" at 1 kHz in a studio whose true value is 0.06 s.
- The fix had two parts: band-dependent envelope smoothing, and re-filtering each band after modulation.

## 6. Binaural receiver (Brown & Duda 1998)
- **Interaural time difference** for a source at 90°: 0.61 ms (unit test), the classic value for an 8.75 cm head.
- **Interaural level difference** at 4 kHz: about 15 dB. At 63 Hz it is about 0 dB, because the head is small compared with the wavelength.
- **Seat differences:** the `output/` folder lets you hear driver vs rear seats (e.g. the stereo image collapses toward the near speakers).

## 7. Verifying the auralization by listening and measuring (and the bug it found)
`roomcli demo` (and `ctest`) writes an analysis figure for every room/seat that compares the dry music with the auralised version. Each figure has:
- spectrograms: dry, through the room, and the difference,
- octave-band power vs time,
- the long-term spectrum,
- tonal change per octave,
- the share of the music's envelope modulation that survives,
- STI from the omni IR.

**What it found**
- **The symptom:** listening tests suggested that bass sounded "muddy and reverberant" at the studio mix position and that the cars sounded "a little muffled". The analysis showed the same thing everywhere:
  - every room added +8 to +23 dB at 63–125 Hz,
  - every room lost 8 to 28 dB in the 8 kHz band,
  - even the lab room did this with an omni source: −16 dB at 8 kHz, where air absorption only explains about −4 dB.
- **The step:** the omni IR spectrum dropped in one ~10 dB step exactly at the 4k/8k band edge (5.6 kHz).
- **The cause: a level-calibration error in the late reverberation.**
  - The ray tracer gives each octave band the energy of a full-band unit impulse.
  - The direct sound and image sources are white impulses, so band b holds only the fraction β_b ∝ bandwidth of that energy.
  - The noise tail was matched to the histogram without β_b, which made it pink relative to the direct sound:
    - about +9 dB at 63–125 Hz,
    - about −14 dB in the 5.6–24 kHz top band (re 1 kHz).
- **The fix:**
  - the tail target is E_hist·β_b,
  - each of the two filter passes uses W^¼, so the cascade's power responses sum exactly to 1 and there are no −9 dB notches at band edges,
  - a regression test checks that the late tail of a frequency-independent room is white within ±2.5 dB (125 Hz–8 kHz).
- **Why the earlier validation passed:** the decay-time checks (T20 vs Eyring, decay scaling) measure decay slopes, not absolute band levels. They could not see a constant per-band offset. Listening plus spectral comparison caught what the decay-time metrics missed.

| tonal change re dry (dB) | 63 / 125 Hz before fix | after fix | 8 kHz before | after |
|---|---|---|---|---|
| Studio, foam-only room (mix position) | +18.0 / +22.7 | +8.3 / +7.7 | −7.7 | −2.0 |
| Lab room (omni source) | +6.3 / +6.1 | +7.0 / +1.9 | −16.0 | −3.7 |
| Compact MPV, driver | +10.8 / +17.7 | +0.8 / +9.8 | −28.4 | −15.4 (−3.5 with coaxial drivers) |

The remaining MPV high-frequency loss came from modelling the 6" door speakers as rigid pistons aimed across the cabin: the driver sits about 70° off-axis, so a 6.5 cm piston beams away from them. Factory door speakers are usually coaxial, so the preset now has a coaxial-tweeter directivity model, with a power-complementary 4th-order split between the cone and a 1.2 cm dome.

## 8. Bass traps vs foam: the treated studio
The old studio is kept as "Foam-Treated Room (no bass traps)". Thin foam and 50 mm panels absorb mids and highs (T20 at 1 kHz ≈ 0.06 s) but not bass (63–125 Hz ≈ 0.8 s), so the music's bass is +8 dB louder and smeared. The fixed "Recording Studio" uses three treatments:
- 100 mm mineral wool on a 100 mm air gap: side and front walls, plus a ceiling cloud,
- a 300 mm absorber on a 250 mm gap across the back wall,
- floor-to-ceiling bass traps in the front corners.

Their absorption comes from the Delany–Bazley model with a porous layer on an air gap (transfer-matrix impedance, Paris random incidence). With that treatment the mix position is within about ±2 dB of dry from 63 Hz to 8 kHz. This makes a good figure pair: same room, same speakers, different treatment.

## 9. Small rooms: the bathroom and the Ryder 237 classroom
- **Bathroom:** an all-tile 12 m³ shell gives T20 ≈ 2.3 s. That matches Eyring for α ≈ 0.02, but it is much longer than a real bathroom sounds (a listening check in a real shower confirmed this). A furnished bathroom has these surfaces:
  - tile to 1.2 m with painted drywall above, and a drywall ceiling (panel absorption at 125 Hz),
  - a door, towels, a bath mat, a tub, a vanity and a toilet.

  With those, T20 is about 0.9 s at 1 kHz. A shower curtain would lower it further, but transmission through it is not modelled.
- **Classroom (Ryder 237), from measured dimensions.** Two presets: *empty* and *75 % occupied* (27 of 36 chairs: 26 seated students as 4-box bodies + the listener).
  - **Measured:** 30 × 20 ft (9.14 × 6.10 m), 108 in (2.74 m) mineral-fibre drop ceiling, thin carpet glued to the slab, a window band on the left wall (36 in sill up to the ceiling, 9 in reveal, 10 in from each end), a 20 × 10 in column in the back wall, a 190 in chalkboard (3 in deep) with a 96 × 60 in pull-down screen, two 18 × 12 × 12 in JBL speakers at the top corners of the screen, 12 tables (6 ft × 18 in, 4 rows of 3, starting 3 ft from the window wall), 36 chairs (mesh seats are acoustically open, so only the perforated backs are modelled, scattered in position and angle), an upright piano (58 × 48 × 22 in), a teacher table with a computer, a recessed back door and a flush side door.
  - **Assumed (verify):** painted block walls, a 48 in tall board, an 8 in door recess, and the speakers as 8 in two-way boxes (vented, −3 dB at 65 Hz). The JBL model number is on the back label.
  - **Occupants:** absorption per student ≈ 0.15 / 0.25 / 0.40 / 0.45 / 0.50 / 0.50 m² Sabine (125 Hz–4 kHz), the usual range for seated adults in light clothing. In the Sabine sum the 26 students add ≈ 12 m² at 1 kHz to the room's ≈ 63 m².

  | seat | T20 500 / 1k / 2k (s), empty | 75 % occupied | STI empty / occupied |
  |---|---|---|---|
  | Front row, centre | 1.01 / 0.76 / 0.73 | 0.88 / 0.64 / 0.65 | 0.73 / 0.77 |
  | Middle row, window side | 1.04 / 0.79 / 0.79 | 0.84 / 0.67 / 0.69 | 0.71 / 0.75 |
  | Back row, centre | 1.05 / 0.79 / 0.79 | 0.90 / 0.67 / 0.69 | 0.70 / 0.74 |
  | Back row, door side | 1.03 / 0.77 / 0.76 | 0.98 / 0.72 / 0.74 | 0.70 / 0.72 |
  | Instructor at the board | 1.00 / 0.77 / 0.76 | 0.92 / 0.71 / 0.74 | 0.74 / 0.77 |

  T20 at Normal quality (`build/paperdata`), STI from the music demos (noise-free). Talking points:
  - **Non-diffuse classroom:** Sabine predicts 0.39 s at 1 kHz (Eyring 0.35 s) but the ray tracer gives ≈ 0.77 s. Nearly all the absorption is in the ceiling; sound travelling horizontally between the hard walls, board and windows rarely reaches it. This is the textbook case where the diffuse-field formulas underestimate T (absorption concentrated on one surface).
  - **ANSI/ASA S12.60** asks for T ≤ 0.6 s (unoccupied, under 283 m³). The model says the empty room fails at 500 Hz–2 kHz; even occupied it stays above 0.6 s. Wall panels on the long walls would help more than more ceiling absorption.
  - **Occupancy** lowers T20 by about 0.1 s and raises STI by about 0.04. A real classroom also has HVAC and student noise, which lowers STI further (not modelled).
  - **LF build-up:** music gains +5 to +6 dB at 125 Hz at most seats: painted block and the slab barely absorb bass, and the tile ceiling absorbs little below 250 Hz.

## 10. How detailed can a room model be? (furnished bedroom)
The bedroom preset is a 38.6 m³ L-shaped room traced from a hand-drawn plan, with 18 furniture solids and 133 surfaces (the speaker cabinets were removed, see section 11). It shows three ways detail helps or stops helping.

1. **Wavelength sets the useful level of detail.** Wavelength λ = c/f is 2.7 m at 125 Hz, 0.34 m at 1 kHz and 4 cm at 8 kHz.
   - Objects much smaller than λ don't reflect specularly at that frequency; sound bends around them (diffraction).
   - **Rule of thumb:** model surfaces larger than about 0.3–0.5 m (bed, desk, wardrobe, appliance stacks, absorbers). Fold smaller detail (books, cables, keyboard, chair legs) into scattering coefficients.
   - This is the convention in commercial room-acoustics software (Vorländer 2008; Autio et al. 2021 on scattering).
2. **Small reflectors lose their bass (Rindel 1986).** A panel of size L reflects specularly only above f_g = c·a*/(2·(L cos θ)²), where a* = 2·d₁·d₂/(d₁+d₂). Below f_g the reflected energy falls 3 dB per octave per dimension. Examples:
   - **Desk top, 1.6 × 0.76 m:** the speaker is 0.15 m and the ear 0.41 m above the desk, 1 m apart, so incidence is grazing (cos θ ≈ 0.49) and a* ≈ 0.45 m. That gives f_g ≈ 0.55 kHz in the short direction. The desk reflection's comb filter therefore matters mainly above about 500 Hz.
   - **Monitor, 0.53 × 0.32 m:** reflects specularly only above about 0.7 kHz (−14 dB at 125 Hz). See `fig10_finite_reflectors`.

   The image-source method applies this per reflection to free-standing objects only. The room's own walls are excluded: in a closed room, image sources of whole walls are exact.
3. **Cost and the mixed-order image method.** The image tree grows as S·(S/2)^(N−1). With 133 surfaces at order 3 that is about 590,000 candidates per speaker, over the 200,000 budget. The old rule simply dropped the whole room to order 2. Now two kinds of surface are treated differently:
   - **Large surfaces** (41 of them: walls, floor, ceiling, and furniture faces of at least 1 m² such as the bed top, desk top and rug) keep order 3.
   - **Small furniture faces** (92 of them) are allowed only in the first two reflections. Rooms with even more objects automatically drop to the first reflection only.

   The ray tracer counts any specular path the image method skipped, so no energy is lost or double counted. The test "ISM + rays = rays alone" gives a ratio of 1.02.

**Limits that more detail does NOT fix:**
- **Modes:** below the Schroeder frequency (f_S ≈ 170 Hz here) the room is modal. A wave solver would be needed.
- **Edge diffraction and transmission:** the entry seat is partly shadowed by the bathroom block, and a closed door is modelled as solid.
- **Material data:** the absorption of the bed, clothes and floor are estimates. They change T20 more than any geometric detail.

**Bedroom results** (T20 at Normal quality; tonal change and STI from the music demos). Speakers are Mackie CR3s (3 in woofer, 0.75 in tweeter, rated 80 Hz–20 kHz, modelled as a vented box, −3 dB at 80 Hz) sitting flat on the desk. The basement has two 20 in deep window wells (26 × 22 in) at the top of the desk wall:

| seat | T20 500 / 1k / 2k (s) | tonal change 63 / 125 / 1k / 8k (dB) | STI |
|---|---|---|---|
| Desk chair (mix position) | 0.42 / 0.37 / 0.33 | −7.7 / −2.0 / +0.5 / −2.1 | 0.85 |
| Sitting on the bed | 0.48 / 0.38 / 0.32 | −11.2 / −1.7 / +0.3 / −2.9 | 0.79 |
| Entry, by the doors | 0.50 / 0.40 / 0.34 | −8.0 / −3.3 / +0.4 / −4.5 | 0.81 |

The remaining 63 Hz loss is the CR3's own bass limit, not the room.

The ray-traced T20 (≈ 0.38 s at 1 kHz) is longer than Eyring's prediction (0.21 s). That is the classic non-diffuse case: the absorbers (bed, clothes, rug) are low or on the side walls, while the hard floor and ceiling are only 2.03 m apart and keep a vertical flutter alive. Sabine and Eyring assume the absorption is evenly spread. Which one the real room follows can be measured (section 11).

## 11. Checking the model against the real room by ear (bedroom), and two more bugs
**The observation.** Sitting at the real desk and then listening to the emulated desk seat, the emulation had less bass ("boom") and less treble ("sizzle"), and its clarity felt boxier than the real, well-placed speakers. The question: is the direct (zero-reflection) sound right, including how the two speakers sum and the stereo differences between the ears?

**Direct-sound check** (`roomcli paths "Bedroom (desk setup)" --seat 1` prints every speaker's direct path and strongest reflections):

| | CR3 L | CR3 R | check |
|---|---|---|---|
| distance | 1.088 m (3.17 ms) | 1.059 m (3.09 ms) | from the plan |
| direction re head (az / el) | +37.1° / −14.8° | −34.9° / −15.2° | |
| interaural time difference | −0.31 ms | +0.30 ms | Woodworth (a/c)(θ + sin θ) = 0.31 ms at 36° |
| interaural level difference, 125 / 1k / 4k / 8k | 0.1 / 3.1 / 11.4 / 15.4 dB | 0.1 / 2.9 / 11.0 / 14.7 dB | spherical head, no pinna |
| angle off the speaker axis | 14.8° | 15.2° | −0.2 to −1 dB from directivity |

Each ear hears both speakers, the far one about 0.3 ms later and head-shadowed, exactly as with real speakers. For centred (mono) content this crosstalk produces the well-known phantom-centre dip around 2 kHz. So the summation and the interaural cues of the direct sound were right. Two modelling errors next to it were not.

**Bug 1: the speaker's own cabinet.** The CR3 cabinets had been modelled as boxes with the driver 1 cm in front of the baffle.
- The baffle face then acted as a mirror 1 cm behind the driver. It created an image source 0.06 ms after the direct sound at −2.6 dB (125 Hz) and −5.9 dB (1 kHz) re direct. Being almost in phase, it boosted everything below ~2 kHz by up to 4 dB (boxy mids) and put a comb notch near 8.6 kHz.
- The box also hid the speaker from the wall behind it, removing that boundary reflection.
- But the baffle is already part of the speaker's directivity model (flat on axis, omnidirectional at low frequencies, beaming at high ones). Fix: no cabinet geometry; the simulator now warns when a speaker sits on an obstacle face.

**Bug 2: the low cut on the direct sound** (`fig15_direct_lowcut_bug`). The speaker's high-pass (the CR3's 80 Hz roll-off) was applied to a direct-sound buffer that ends 18 samples (0.4 ms) after the arrival. The recursive filter's ringing was cut off there. That turned the 24 dB/oct roll-off into a −5 dB shelf reaching up to ~500 Hz, with the wrong phase relative to the early reflections (which were filtered correctly). Every room was affected: for example, the studio mix position changed by up to 2 dB at 250 Hz once fixed. Fix: every filtered buffer now rings out (3/f_c). A regression test checks the direct sound: −24.6 / −6.0 / −0.1 dB at 40 / 80 / 250 Hz for an LR4 high-pass at 80 Hz.

**Low-cut shape.** An LR4 high-pass (−6 dB at f) is the right shape for a crossover to a subwoofer. A speaker's own bass roll-off is its box alignment: a vented box behaves like a 4th-order Butterworth high-pass (Thiele 1971), −3 dB at the rated limit. Speakers now have a "High-pass shape" setting (LR4 crossover / vented / sealed). The CR3s and the classroom JBLs use the vented shape.

**Effect at the desk seat** (music tonal change re dry, binaural, 63 / 125 / 1k / 8k Hz): before −16.9 / −4.8 / +0.2 / −2.6 dB, after −7.7 / −2.0 / +0.5 / −2.1 dB. The direct-to-reflected energy ratio at the desk is now −5 to −7 dB in every octave. That is consistent with the diffuse-field estimate (≈ −3 to −5 dB) plus the strong desk and ceiling reflections.

**What can still make the emulation differ from the real seat** (most likely first):
1. **Headphones vs speakers.** The binaural receiver is a pinna-less spherical head without head tracking, so phantom images tend to sit inside the head and are vaguer than with real speakers. Externalisation needs individual pinna cues and head movement (a classic binaural-synthesis limitation). The binaural render must be heard on headphones; through the speakers you get the room twice plus crosstalk.
2. **Playback level.** At lower levels bass and treble sound weaker (equal-loudness contours, ISO 226). Match levels before comparing.
3. **Room modes.** Below f_S ≈ 170 Hz the real room has modal peaks at the desk that geometric acoustics cannot reproduce. This is the case for the FDTD extension.
4. **The CR3's real response.** It is modelled as flat on axis between its 80 Hz limit and 20 kHz.
5. **The late decay.** The model predicts T20 ≈ 0.38 s at 1 kHz, Sabine 0.24 s. If the real room is closer to Sabine, the model has about 2 dB too much reverberant energy and therefore less clarity. This one can be measured.

**In-room measurement** (`roomcli sweep`, then `roomcli measure <recording> --preset <room> --seat N`):
- **Signal:** exponential sine sweeps (Farina 2000), 8 s, 20 Hz–20 kHz, played through the left speaker, then the right, then both, with 3 s gaps.
- **Recording:** any mic at the listening position at ear height (head absent, so compare with the Omni receiver).
- **Processing:** regularised spectral deconvolution gives three impulse responses. Per octave band, the decay is truncated where it meets the noise floor (Lundeby et al. 1995), the noise is subtracted and the tail compensated (ISO 3382-1). The tool then compares T20, EDT, C50 and C80 with the simulated seat, plus the right-minus-left arrival time (playback latency cancels). It writes `fig14` data.
- **Self-test:** a synthetic recording (the sweep convolved with simulated IRs, plus noise at −62 dB and 60 Hz hum at −45 dB) recovers T20/EDT within 0.01 s, C50/C80 within 0.2 dB and the R−L arrival within 0.01 ms.
- **Practical:** switch the AC/HVAC off; use a raw/unprocessed recording mode (no noise suppression or auto gain); expect a phone mic to roll off below ~100 Hz, so trust its low bands and response shape only roughly.

## References (verify page numbers against the PDFs in `research/`)
1. S. D. Ewert, N. Gößling, O. Buttler, S. van de Par, H. Hu. Computationally-efficient rendering of diffuse reflections for geometrical acoustics based room simulation. *Acta Acustica* 9: 9, 2025. doi:10.1051/aacus/2024062
2. H. Autio, N.-G. Vardaxis, D. Bard Hagberg. The influence of different scattering algorithms on room acoustic simulations in rectangular rooms. *Buildings* 11(9): 414, 2021. doi:10.3390/buildings11090414
3. J. Smardzewski, T. Kamisiński, D. Dziurka, R. Mirski, A. Majewski, A. Flach, A. Pilch. Sound absorption of wood-based materials. *Holzforschung* 69(4): 431–439, 2015. doi:10.1515/hf-2014-0114
4. F. Merli, S. Bouzit, Y. Taha, C. Buratti. Thermal and acoustic performance of gypsum plasters mixed with different additives. *Applied Sciences* 13(18): 10480, 2023. doi:10.3390/app131810480
5. W. D'Andrea Fonseca, F. Ramos de Mello, D. Rocha Carvalho, P. H. Mareze, O. M. Silva. Measurement of car cabin binaural impulse responses and auralization via convolution. *I3DA 2021*, IEEE. doi:10.1109/I3DA48870.2021.9610834

**Method references used in the code** (cite if discussed):
- Farina, A., "Simultaneous measurement of impulse response and distortion with a swept-sine technique", 108th AES Convention, Paris, 2000, preprint 5093 (sweep measurement)
- Lundeby, A., Vigran, T. E., Bietz, H., Vorländer, M., "Uncertainties of measurements in room acoustics", Acustica 81: 344–355, 1995 (noise truncation)
- Thiele, A. N., "Loudspeakers in vented boxes", JAES 19(5): 382–392 and 19(6): 471–483, 1971 (vented-box alignments)
- Woodworth, R. S., *Experimental Psychology*, Holt, 1938 (ITD formula)
- ISO 226 (equal-loudness contours); ANSI/ASA S12.60 (classroom acoustics)
- Allen & Berkley, JASA 65(4): 943–950, 1979 (image method)
- Rindel, J. H., "Attenuation of sound reflections due to diffraction", Proc. Nordic Acoustical Meeting (NAM-86), 1986 (finite-reflector correction; verify pages)
- Vorländer, M., *Auralization*, Springer, 2008 (modelling detail vs wavelength, finite reflectors)
- Borish, JASA 75(6): 1827–1836, 1984 (image method for arbitrary polyhedra)
- Brown & Duda, IEEE Trans. Speech Audio Process. 6(5): 476–488, 1998 (spherical-head binaural model)
- Delany & Bazley, Applied Acoustics 3(2): 105–116, 1970 (porous absorber model)
- Schroeder, JASA 37(3): 409–412, 1965 (backward-integrated decay)
- ISO 3382-1 (room-acoustic parameters)
- ISO 9613-1 (air absorption)
