# YoVox factory presets: working list

The factory library gets built in **M11**. This list collects names and sound ideas until then.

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
