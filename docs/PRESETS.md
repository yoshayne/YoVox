# YoVox factory presets: working list

The factory library was built in **M12c** (70 presets, listed at the end). This file holds the names and sound plans.

**Privacy rule:** this file holds only preset names and sound descriptions. The artist and song references behind each preset stay off this repository, in Shayne's private list. They must never appear in the plugin, the manual or marketing (see `CLAUDE.md`, open questions).

**Before release:** a lawyer reviews the final names. Plain descriptive names like "Radio Ready" or "Trap Lead" are common across the industry and usually low-risk. Still, check them against the big vendors' preset lists so YoVox never copies another seller's names (`CLAUDE.md` §1.1).

## Name status key

- **Safe:** vibe or genre words only.
- **Check:** the name uses an artist's well-known nickname, album title or label slang. That points at one specific person, which is the risky kind. Each has a safer alternative listed.

## List (batch 1, from Shayne, 2026-12-16)

The categories come from `SPEC_UI.md` §4: Clean, Radio, Hype, Natural, Hard Tune, Dream, Favorites. The parts come from §6: Lead, Hook, Doubles, Ad-libs, Background.

| Preset | Name status | Category | Part | Sound plan (gets tuned by ear in M11) |
|---|---|---|---|---|
| Silk Pop | Safe | Radio | Lead | Fast, clean tuning that still lets runs through; bright air; steady compression; gentle de-ess; short plate; light slap delay |
| Breezy Motion | **Check** | Hype | Lead | Smooth R&B lead: medium tuning that keeps runs; warm low-mids; smooth compression; soft reverb; ducked 1/8 delay |
| Pluto Mode | **Check** | Hard Tune | Lead | Hardest tuning (0 ms, no flex); darker top end; heavy compression; some saturation; long ducked delay; dark reverb |
| Slime Architecture | **Check** | Hard Tune | Lead, Ad-libs | Hard tuning with a wide voice range for yelps and slides; saturation; doubler width; ducked delay |
| Velvet R&B | Safe | Natural | Lead | Slower tuning with high Flex and Humanize; warm EQ; smooth compression; dark plate |
| Dark Melody | Safe | Dream | Hook | Firm tuning; low-pass to darken; big dark reverb; ducked delay |
| Radio Ready | Safe | Radio | Lead | Medium-fast tuning; presence lift; firm compression; de-ess; short room; limiter on |
| Trap Lead | Safe | Hype | Lead | Fast tuning; tight low cut; punchy compression; saturation; ducked 1/4 delay |
| Hard Tune | Safe | Hard Tune | Lead | The plain robotic preset: 0 ms, no flex, no humanize; little else added |
| Airy Vocals | Safe | Dream | Lead, Background | Gentle tuning; big air shelf; light compression; wide spread; long bright reverb |
| Studio Natural | Safe | Natural | Lead | Light, slow tuning; small EQ moves; gentle compression; small room |
| Stadium Lead | Safe | Radio | Lead | Medium tuning; strong presence; heavy compression; wide doubles; big hall with ducking |

### Safer alternatives for the "Check" names

Decision (Shayne, 2026-12-16): keep the three "Check" names as they are for now, and have the lawyer review them before release. Use an alternative only if the lawyer advises against a name.

| Current | Why it's flagged | Alternatives |
|---|---|---|
| Breezy Motion | "Breezy" is a well-known artist nickname and an album title | Smooth Motion, Easy Glide, Cool Motion |
| Pluto Mode | "Pluto" is a well-known artist nickname and an album title | Orbit Mode, Deep Space, Cold Orbit |
| Slime Architecture | "Slime" is tied to one artist's label and slang, and that label was in a widely covered court case | Liquid Architecture, Melt Mode, Drip Architecture |

### Notes

- Saturation, reverb, delay, ducking and the limiter arrive in M7; Cleanup in M8; Width in M9. Every preset gets its final settings by ear in M11, once all modules exist.
- Each preset stores every parameter, the macro positions and the Quick/Studio mode (`SPEC_UI.md` §6).

## Module presets (M11d, built 2026-12-17)

Each module menu's own presets. YoVox's own descriptive words, made up for YoVox; no artist, song, brand or other seller's preset names. They go to the lawyer review with the factory list.

- **Dynamics (Comp + De-Ess):** Start Fresh, Light Touch, Silk Leveler, Velvet Wall, Full Body, Up Front, Punch Lane, Stack Glue, Warm Pressure, Rap Upfront, Soft Ballad, Parallel Squash, S Tamer.
- **Tone:** Start Fresh, Clean Low End, Mud Cut, Air Lift, Warm Chest, Pop Polish, Rap Presence, Smooth Top (dynamic presence band), Boom Control (dynamic low-mid band), Thin Backing, Dark Vintage.
- **Saturate:** Start Fresh, Gentle Warmth, Tube Glow, Edge, Thick Harmonics, Vintage Reel, Sparkle, Shine and Grit, Hard Crunch, Lo-Fi Heat.
- **Space:** Start Fresh, Small Room, Big Room, Ballad Hall, Night Hall, Vocal Plate, Clean Digital, Tight Ambience, Slap Back, Wide Echo, Dream Wash.
- **FX:** Start Fresh, Soft Chorus, Slow Phase, Phone Call, Walkie Talkie, Old Cassette, Wobble Tape, Dirty Amp, Drift, Section Stack.

## Factory library (M12c, built 2026-12-17)

70 factory presets, 10 per style, all with original names. Each one sets the whole plugin except the song settings (key, scale, custom notes, reference tuning, latency mode, bypass), so it sounds the same whatever was set before. Shayne's 12 names from batch 1 are included; the rest are plain descriptive words. **The whole list goes to the lawyer review before release** (the three "Check" names above still need it).

| # | Preset | Style | Part | Name status |
|---|---|---|---|---|
| 1 | Silk Pop | Pop | Lead | Safe |
| 2 | Radio Ready | Pop | Lead | Safe |
| 3 | Stadium Lead | Pop | Lead | Safe |
| 4 | Bright Hook | Pop | Hook | Safe |
| 5 | Pop Doubles | Pop | Doubles | Safe |
| 6 | Glossy Stack | Pop | Background | Safe |
| 7 | Sweet Ballad | Pop | Lead | Safe |
| 8 | Dance Topline | Pop | Hook | Safe |
| 9 | Ad-lib Sparkle | Pop | Ad-libs | Safe |
| 10 | Acoustic Pop | Pop | Lead | Safe |
| 11 | Velvet R&B | R&B | Lead | Safe |
| 12 | Breezy Motion | R&B | Lead | **Check** |
| 13 | Smooth Runs | R&B | Lead | Safe |
| 14 | Late Night | R&B | Lead | Safe |
| 15 | Silk Harmonies | R&B | Background | Safe |
| 16 | Neo Soul | R&B | Lead | Safe |
| 17 | Slow Jam Hook | R&B | Hook | Safe |
| 18 | Honey Doubles | R&B | Doubles | Safe |
| 19 | Falsetto Air | R&B | Lead | Safe |
| 20 | Quiet Storm Ad-libs | R&B | Ad-libs | Safe |
| 21 | Rap Upfront | Hip-Hop | Lead | Safe |
| 22 | Boom Bap Lead | Hip-Hop | Lead | Safe |
| 23 | Punchy Verse | Hip-Hop | Lead | Safe |
| 24 | Hype Ad-libs | Hip-Hop | Ad-libs | Safe |
| 25 | Radio Rap | Hip-Hop | Lead | Safe |
| 26 | Chorus Stack | Hip-Hop | Hook | Safe |
| 27 | Gang Vocals | Hip-Hop | Background | Safe |
| 28 | Lo-Fi Bars | Hip-Hop | Lead | Safe |
| 29 | Phone Verse | Hip-Hop | Ad-libs | Safe |
| 30 | Doubled Bars | Hip-Hop | Doubles | Safe |
| 31 | Trap Lead | Trap | Lead | Safe |
| 32 | Pluto Mode | Trap | Lead | **Check** |
| 33 | Slime Architecture | Trap | Lead | **Check** |
| 34 | Melodic Trap | Trap | Hook | Safe |
| 35 | Ad-lib Yelps | Trap | Ad-libs | Safe |
| 36 | Cold Hook | Trap | Hook | Safe |
| 37 | Drill Verse | Trap | Lead | Safe |
| 38 | Trap Doubles | Trap | Doubles | Safe |
| 39 | Dark Trap Choir | Trap | Background | Safe |
| 40 | Space Trap | Trap | Lead | Safe |
| 41 | Hard Tune | Hard Tune | Lead | Safe |
| 42 | Robot Lead | Hard Tune | Lead | Safe |
| 43 | Glide Steps | Hard Tune | Lead | Safe |
| 44 | Cyber Hook | Hard Tune | Hook | Safe |
| 45 | Metal Choir | Hard Tune | Background | Safe |
| 46 | Chrome Doubles | Hard Tune | Doubles | Safe |
| 47 | Digital Ad-libs | Hard Tune | Ad-libs | Safe |
| 48 | Dance Robot | Hard Tune | Hook | Safe |
| 49 | Retro Synth Voice | Hard Tune | Lead | Safe |
| 50 | Low Robot | Hard Tune | Lead | Safe |
| 51 | Airy Vocals | Dream | Lead | Safe |
| 52 | Dark Melody | Dream | Hook | Safe |
| 53 | Cloud Lead | Dream | Lead | Safe |
| 54 | Shoegaze Haze | Dream | Lead | Safe |
| 55 | Ether Pads | Dream | Background | Safe |
| 56 | Floating Hook | Dream | Hook | Safe |
| 57 | Dream Doubles | Dream | Doubles | Safe |
| 58 | Whisper Verse | Dream | Lead | Safe |
| 59 | Echo Ad-libs | Dream | Ad-libs | Safe |
| 60 | Night Drive | Dream | Lead | Safe |
| 61 | Studio Natural | Natural | Lead | Safe |
| 62 | Barely There | Natural | Lead | Safe |
| 63 | Live Room | Natural | Lead | Safe |
| 64 | Singer-Songwriter | Natural | Lead | Safe |
| 65 | Choir Blend | Natural | Background | Safe |
| 66 | Natural Doubles | Natural | Doubles | Safe |
| 67 | Gospel Lift | Natural | Lead | Safe |
| 68 | Front Porch | Natural | Lead | Safe |
| 69 | Rock Grit | Natural | Lead | Safe |
| 70 | Soft Harmony | Natural | Hook | Safe |
