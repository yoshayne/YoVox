# SPEC_UI.md — YoVox interface specification

Companion to `CLAUDE.md`. Ground rules in `CLAUDE.md` §3 apply to everything here.

---

## 1. Design direction

**Machined metal, futuristic but calm (Shayne's decision, 2026-12-17, from the "Option C, textured" mockup; replaces the earlier flat near-black direction):** brushed-metal panels with corner screws, dark glass screens for every graph and the pitch orb, recessed wells for meters and slider tracks, machined knobs with a knurled rim, champagne-gold accents (`#D4A85A`), clean sans-serif type.

- **Two looks:** **Silver** (light brushed metal) is the default; **Black** (dark machined metal) is chosen in Settings. The look is a per-computer preference saved in YoVox's settings file with the window size; it is not a parameter and is not saved in projects or presets, so it can never change the sound. Graphs, the orb and the note view stay dark glass in both looks.
- **Value glow:** a knob or slider glows with its own setting, so you can see what you are doing: Drive glows hotter (amber to red-orange), Excite glows towards icy white, Saturate Tone from deep amber to bright cream, Tone/gain sliders warm when boosting and cool blue when cutting; other knobs use a gold arc whose halo grows with the value. Glow is a value display, never decoration.
- Gold still means selection, active controls, important values or signal activity. Avoid neon, lens flares and clutter. The interface must be original and must not imitate any commercial plugin.

**Build order for visuals:** M12a draws the whole look in code (vector shapes, gradients, a generated grain texture), so it scales cleanly at every window size. M12b adds the orb's circular spectrum, grouped Studio tabs and the Studio Pitch piano roll. Use a simple flat icon for Saturate, not a photographic object.

Typography: body and value text at least ~14 px at the default window size; high contrast between labels and background; consistent knob style (dark metal knob, restrained gold value arc). Window is resizable (offer 100% / 125% / 150% presets).

---

## 2. Two modes, one engine

Persistent **Quick / Studio** toggle. Quick is the default for new users. Switching changes presentation only: parameter values, automation, DSP state, and audio output stay identical (bit-identical test in `CLAUDE.md` §6).

### 2.1 Control mapping rule

Quick controls are either **views** (the same APVTS parameter as the Studio control) or one of the **five macro parameters** (`SPEC_DSP.md` §2). There are no hidden duplicate parameters.

| Quick control | What it is |
|---|---|
| Pitch: Key, Scale, Retune, Correction, Flex Tune, Humanize | Views of `key`, `scale`, `retuneSpeed`, `amount`, `flexTune`, `humanize` |
| Tone: Low, Low Mid, High Mid, Presence, Air | Views of the **gain** of EQ Bands 1, 2, 3, 4, 5 (Presence added to Quick at Shayne's request after M11, 2026-12-17) |
| Comp: Compression | Macro parameter `quickCompIntensity` |
| De-Ess: Sibilance | Macro parameter `quickDeEssIntensity` |
| Saturate: Drive, Type | Views of `satDrive`, `satType` |
| Space: Reverb/Delay toggle, Decay, Pre-Delay, Mix | Views of the reverb or delay parameters for the selected side |
| Easy Controls | Macro parameters `macroCleanHype`, `macroNaturalHardTune`, `macroDryWetSpace` |

If Studio changes a band's frequency or type, its Quick slider still controls that band's gain and shows a small "customized" dot.

**EQ hard borders (Shayne's decision, 2026-12-16, "Option A").** Each band's frequency is limited to its own zone, so a Studio node can never be dragged into a neighbour's area and the Quick sliders always mean what their labels say. Zones (overlapping, so neighbours can still meet): Band 1 Low 20–400 Hz, Band 2 Low Mid 150 Hz–2 kHz, Band 3 High Mid 800 Hz–8 kHz, Band 4 Presence 2–12 kHz, Band 5 Air 5–20 kHz. The Studio graph shades the selected band's zone while dragging. This changes the band frequency parameter ranges, so it is built before the factory preset library (M12) depends on the old ranges.

**The compressor knob shows what Studio did.** Quick "Compress" is still the `quickCompIntensity` macro, and it scales the Studio settings rather than replacing them. So the Quick card makes the link visible: the knob's ring shows the live gain reduction from the engine, and a one-line note under it reads, for example, "Studio: 3:1 at −18 dB → 4.2:1 at −22 dB now". Comp Studio shows the effective ratio and threshold next to the user's values, plus a "Use these settings fully" button that sets intensity back to its neutral. After M12c it also has an **Auto Makeup** button (on by default) next to Auto Release, and the note line shows the makeup it adds ("Auto Makeup +3.4 dB").

### 2.2 Quick Mode

The fast vocal-finishing workspace. **Since M12a every module is on screen at once** in brushed panels around the pitch orb (left: Cleanup, Tone, Compressor + De-Ess; centre: Pitch; right: Saturate + Width, FX, Space), with the Easy Macros row underneath. Each panel header has the module's power button and, for modules with module presets, a small preset button that opens that module's preset menu (a tick marks the preset that still matches). The chain strip is Studio's navigation and is not shown in Quick. Large readable values, clear labels, immediate feedback. Do not expose threshold, ratio, attack, release, Q, or detailed filter settings in Quick.

- **Cleanup (M8):** Noise, Plosives and Breaths knobs (how much of each to remove) plus a small activity light.
- **Pitch:** the orb (machined bezel, glass sphere) shows the sung note, its cents (a marker on a −50..+50 ring) and the target note, with VOICED/UNVOICED and the key/scale; the glass glows with the live input level (M12b replaces the glow with a circular spectrum that pulses with the voice). Retune/Correction left of the orb, Flex-Tune/Humanize right, the scale-aware keyboard and the key/scale picker (compact: the 12 keys in one row, the scales in two rows of five) underneath.
- **Key/scale picker (both modes, added after M9 at Shayne's request):** a Flats | Sharps switch, a 3 × 4 grid of the 12 keys, and two columns of scale buttons (Major, Minor, Pent Maj, Pent Min, Harm Maj, Harm Min, Dorian, Blues, Chromatic, Custom). The key is filled gold, other scale notes have gold text, notes outside the scale are dimmed, and a line underneath spells the notes ("Notes: A B C D E F Ab"). With Custom selected, clicking a note in the grid turns it on or off (this replaces the separate row of 12 note-mask buttons). Flats/Sharps only changes how note names are spelled everywhere in the UI; it is saved with the project and never changes the sound. Styling is YoVox's own (gold on dark, rounded buttons), not a copy of any reference picture.
- **Tone:** five vertical sliders (Low, Low Mid, High Mid, Presence, Air), one per EQ band, plus a small response curve.
- **Comp:** one large Compression knob plus gain-reduction meter.
- **De-Ess:** one large Sibilance knob plus a small activity/reduction display. **The de-esser is one knob in both modes** (Shayne's decision, 2026-12-16): there is no detailed De-Ess Studio screen (see §2.3).
- **Saturate:** Drive knob, **Excite** knob (the exciter, its own control; Shayne's decision 2026-12-16), and type selector (Tape, Tube, Soft Clip). Studio adds Tone and Mix next to them.
- **Width (M9):** Double and Width knobs.
- **Space:** Reverb/Delay selector with Mix, Decay, Pre-Delay, plus a Duck knob (M7).
- **Easy Macros (called Easy Controls before M12a; Quick only):** Clean↔Hype, Natural↔Hard-Tune, Dry↔Wet Space. **Three only** (Shayne's decision, 2026-12-16: no Warm↔Bright or Narrow↔Wide macros). Document the mapping (`SPEC_DSP.md` §3) in a tooltip/info popover per macro.

### 2.3 Studio Mode

The detailed workspace. The chain strip stays at the top; the selected module fills the main work area. **There is no bottom row of module cards** (Shayne's decision, 2026-12-16: tabs on top plus cards at the bottom showed every module twice). Instead each chain-strip tab is two lines tall in Studio: the module name and a short live summary of its state (for example "Noise 30%", "G Maj", "HP 80 Hz", "GR −5 dB", "Tape 20", "Rev 15%"), plus its power button. Everything stays in one window.

- **Pitch Studio:** full live pitch visualization (§3), the key/scale picker (custom notes are edited in its key grid), detailed controls, voice range, latency mode, correction behavior.
- **Tone Studio (v1 scope):** large frequency graph with draggable band nodes; band popup (type: Bell/Low Shelf/High Shelf, Freq, Gain, Q, bypass; Slope shown only for shelf bands); HP and LP toggles with frequency and 12/24 dB/oct slope; Add Band up to five bands; real-time spectrum analyzer with Analyzer on/off and Pre/Post source; display range selector (12/18/24 dB, display only). **Not in v1:** per-band solo, notch type, Stereo/mid-side dropdown (hide the dropdown from the mockup), EQ-specific A/B (use the global A/B).
- **Comp Studio:** threshold, ratio, attack, release, auto-release, knee, makeup, parallel mix, sidechain HPF, gain-reduction meter.
- **De-Ess Studio:** the same single Sibilance knob as Quick, shown large with the activity/reduction display. Frequency, threshold, range and Wideband/Split stay as parameters (presets and automation can set them) but have no Studio controls.
- **Saturate Studio:** type, drive, tone, mix, oversampling status or quality if exposed.
- **Space Studio:** separate Reverb and Delay panels: tempo sync, decay, size, pre-delay, damping, feedback, filter, mix, optional ping-pong, and ducking amount per effect with a shared release (M7).
- **Cleanup Studio (M8):** gate threshold/range/release with a level meter and threshold marker; plosive amount and frequency; breath amount and sensitivity; activity readouts from the engine.
- **Width Studio (M9):** Double, Detune, Delay and Width knobs; a live left/right correlation (mono-safety) meter from the engine. (Built without a separate mix knob: Double is the amount; see SPEC_DSP 1.9.)
- **Tone Studio dynamic bands (M10):** the band panel has a second column: a Dynamic switch with Threshold, Range, Attack and Release knobs (enabled only while Dynamic is on) and a live "Now −3.2 dB" line from the engine ("Static band" when off). On the graph a dynamic band's node gets an outer ring; while it moves, a white live curve is drawn over the set curve (which dims) with a line and dot from the set gain to the live gain. The Tone tab summary adds "Dyn N". Quick mode is unchanged (its sliders still view the band gains).

Studio provides precise numeric readouts and double-click value entry where practical. All meaningful controls are host-automatable.

---

## 3. Studio live pitch visualization (required feature)

Driven by the real detector and correction engine, never simulated. For each valid analysis hop, show:

1. **Detected note** (with octave where useful).
2. **Nearest target note** from the selected key, scale, and custom note mask.
3. **Pitch deviation** from the target in cents, signed (for example `+18 cents`).
4. **Correction in real time:** amount applied and resulting corrected pitch; clearly distinguish detected from corrected.
5. **Voicing state:** explicit `VOICED` / `UNVOICED`. Breaths, `S`, `T` are shown as unvoiced / no stable note, never given a fabricated pitch. The detector is not a phoneme recognizer; do not claim to identify consonants.

**Graph:** subdued line for original/detected pitch, primary bright line for corrected pitch, stepped target-note bands from the active scale and mask, legend (`Original`, `Corrected`, `Target`), numeric readouts beside it, and a confidence/voicing indicator. When unvoiced or below the confidence threshold, show `UNVOICED` or `NO PITCH`, fade/hold briefly for readability, and pass audio through uncorrected. UI smoothing and hold never affect the audio path.

**Keyboard:** lights only the notes allowed by the active key/scale/mask; the current target note is brightest. Never light notes outside the scale.

**Threading:** the audio thread publishes compact pitch frames via a lock-free queue or atomics; the message thread renders them. The UI never blocks audio or runs DSP.

---

## 4. Main window layout

Built in M12a on a fixed 1480 × 840 design canvas that is scaled to the window (Window size 75/90/100/125/150% in Settings, or drag the corner; the shape stays fixed, and the first size is the largest of 75/90/100% that fits the screen).

- **Top bar (M12c):** YoVox wordmark, Quick Mode | Studio Mode switch, preset name with < and > (a `*` after the name means the settings were changed since it was loaded; clicking the name opens the scrollable drop-down: search box, Favourites first, then each style, a heart on every row and a tick on the current preset), **Save** (opens the Presets page at Save), **A | B | A>B** compare (two complete settings; A>B copies the one you hear to the other), **Undo | Redo** (up to 100 steps; a burst of knob moves and a preset load each count as one step), and the real **latency readout** (milliseconds, from the actual reported latency).
- **Left rail:** page buttons: **Vocal** (Quick panels or the Studio module), **Chain** (M12b: the whole signal chain left to right as cards, Input → Cleanup … Space → Output, grouped Clean / Tune / Shape / Color / Space, each with its power button, live summary and, where it has one, a live activity bar from the engine (gate, gain reduction, de-ess, duck); clicking a card opens that module in Studio), **Presets** (M12c: full browser by style and vocal part, with search, details, Load, Favourite, Delete for your own presets, and Save with name, style and part), and **Settings** (Look, Latency mode, Note names, Window size).
- **Chain strip (Studio only since M12a; two lines with a live summary, §2.3):** tabs for Cleanup, Pitch, Tone, Comp, De-Ess, Saturate, Width, FX, Space, grouped since M12b under small captions with gaps between groups: CLEAN (Cleanup), TUNE (Pitch), SHAPE (Tone, Comp, De-Ess), COLOR (Saturate, Width, FX), SPACE (Space). **Clicking a tab selects that module; the power icon on the tab toggles its bypass.**
- **Main area:** the Quick panels (§2.2) or the selected Studio module in one large panel, with that module's preset menu in the panel header.
- **Bottom bar:** input meter (segmented, peak readout), **Auto Level** button with the gain it is adding (after M12c), Input Trim, global Mix slider, Output Gain, Safety Limiter with its live reduction, Bypass, output meter. The meters are not duplicated elsewhere.

All important controls stay legible at the target size and when resized.

---

## 5. Macro-following knobs (M12b)

Shayne's decision, 2026-12-17 (replaces the earlier gold-tick idea, which was never built): when a macro offsets a control, the control's pointer and value ring show the *effective* value from the engine's own macro maths, so the knob or slider visibly moves while the macro turns, in Quick and Studio. A small gold mark on the arc stays at the user's own value, and the value box shows the effective value with the user's value in its tooltip. At the macro's neutral the mark and the pointer coincide. Dragging the control edits the user's own value (the pointer stays offset by the macro). Display only: the macro never writes the parameter, so presets, automation and the neutral test are unchanged. Covers the Easy macros (Clean/Hype, Natural/Hard-Tune, Dry/Wet Space) and Quick's Compress and De-Ess intensity knobs.

Built in M12b: the controls that follow are Comp threshold/ratio/makeup, Presence and Air gains (also the Studio EQ graph's nodes 4 and 5, with a gold diamond at your gain), Saturate Drive, De-Ess threshold/range, Retune, Correction, Flex-Tune, Humanize, Reverb and Delay Mix and Reverb Decay. One shared function (`MacroEngine::apply`) is used by both the engine and the knobs, so what you see is what you hear.
---

## 6. Presets

Factory and user presets store all parameters and macro positions; user presets also store `uiMode`. Built in M12c: 70 factory presets (10 each for Pop, R&B, Hip-Hop, Trap, Hard Tune, Dream, Natural), each tagged with a vocal part. Presets never change the song settings: key, scale, custom notes, reference tuning, latency mode and bypass. Factory presets leave Quick/Studio as it is; your own presets restore the mode they were saved in. A **Default** preset (every setting at its start value, what a new YoVox starts on) heads the list. Factory presets load with the three Easy macros at 50%, their sound built into the knobs (2026-12-18), and Compression/De-Ess at the preset's own starting point: 50% for most (half the designed amount, room to turn up), 75–100% for presets whose sound is the compression (2026-12-18, after Shayne's listening test). Your presets are files in `Documents/YoVox/Presets` (`.yovoxpreset`), favourites are in `Documents/YoVox/Favourites.txt`; the project remembers which preset is loaded. A large original factory library by M12 (Shayne wants well beyond 30), across the categories in §4 and also sorted by genre and vocal part (Lead, Hook, Doubles, Ad-libs, Background). Names and content must be original; see the preset-naming note in `CLAUDE.md`'s open questions.

### 6.1 Module presets (M11d, built 2026-12-17)

A "… presets" menu with < and > buttons sits at the top right of the Tone, Comp, De-Ess, Saturate, FX and Space panels, in both Quick and Studio. Comp and De-Ess share one **Dynamics** menu. There are five menus: Dynamics, Tone, Saturate, Space, FX (55 presets in all; the list is in `docs/PRESETS.md`).
- A module preset sets **every** parameter of its own module: the values it names, and the defaults for the rest. So it always sounds the same, whatever was set before. It never touches another module, the Easy macros, Mix, the gains or pitch, and it turns its own module on.
- **Dynamics also sets the Comp and De-Ess Quick knobs** (Shayne's Ableton test, 2026-12-17: the presets seemed to change nothing in Quick). Every Dynamics preset puts Compression at 100%, so the preset is heard exactly as set and the knob visibly moves; turn it down to taste. Start Fresh puts it back to its default, 50% (65% until 2026-12-18). In a factory preset, the preset's own starting point for the knob applies instead (§6).
- Each menu starts with **Start Fresh** (the module's defaults). While the module's settings still match a preset, the menu shows its name; after any change it shows **Custom**.
- Module presets are not stored separately: the project saves the parameters, and the menu recognises the preset from them.

---

## 7. Reference mockups

- `docs/ui/mockup-quick.png` — Quick Mode layout (pitch orb, Easy Controls, five module cards, chain strip, meters).
- `docs/ui/mockup-studio-eq.png` — Studio Mode, Tone (EQ) workspace: tab strip with bypass icons, large EQ graph with draggable nodes and analyzer, band popup, compact module cards at the bottom (dropped, see §2.3), Mix / Output Gain / Limiter bar, latency readout.

- **Clickable mockup of the finished plugin (2026-12-16):** a private claude.ai artifact, "YoVox interface mockup" (https://claude.ai/artifact/KgrpnnTj6yUf9Xtq7qjRRK). It shows both modes with every module through M10 and includes the decisions above. Values in it are simulated. Where it and the PNGs disagree, the clickable mockup and this spec win.

**These are visual references, not pixel specs. All numbers shown are placeholders.** Known mockup issues to correct in the real build:

- Quick mockup: the pitch readout shows G# at +18 cents with target G in G Major. G# is not in G Major and the target would be A. The real display derives everything from the engine.
- Studio EQ mockup: the Band 3 popup reads +5.5 dB while its node sits near +9 dB; real nodes and readouts come from the same parameter. The popup covers part of the frequency axis; position popups so they do not hide axis labels. The `Stereo` dropdown, per-band `A/B`, and Slope on Bell bands are not in v1 (see §2.3).
- The two mockups place the chain strip differently; use the Studio placement (top of the work area) in both modes.
- **Pitch Studio** (the live pitch graph screen) has no mockup yet. **Shayne's direction (2026-12-15):** a scrolling, watch-only note view. The main area shows a piano keyboard down the left edge with horizontal note lanes; lanes for notes in the active scale/mask are highlighted. The last several seconds of singing scroll past as a subdued detected-pitch line, a bright corrected-pitch line, and target-note bars, following the §3 graph rules. The detailed controls move to a side panel beside the graph. Quick mode keeps the simple controls (Key, Scale, Retune, Correction). The view is not editable: there are no draggable notes (see `CLAUDE.md` §5's v1.1 backlog for that). Shayne shared a screenshot of a commercial note editor as a reference for the *kind* of view (notes on a piano-roll grid). Per `CLAUDE.md` §1.1, YoVox's layout, colours, icons and wording must be original. Use the general piano-roll idea only, and follow the visual language in §1.
