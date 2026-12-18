#include "FactoryPresets.h"

#include <map>

namespace FactoryPresets
{
namespace
{
    struct Pitch    { float retuneMs = 20.0f, amount = 100.0f, flex = 0.0f, humanize = 0.0f; int range = 1; };
    struct Cleanup  { float gateDb = 0.0f, plosive = 0.0f, breathDb = 0.0f; };
    struct Doubles  { float amount = 0.0f, detune = 8.0f, delayMs = 20.0f, spread = 100.0f; };
    struct Macros   { float hype = 50.0f, hard = 50.0f, wet = 50.0f; };

    using Values = std::vector<std::pair<juce::String, float>>;

    // Delay note indices (Params::dlyNoteChoices).
    constexpr float note8th = 5.0f, noteQuarter = 8.0f, noteHalf = 10.0f;

    Preset make (const char* name, const char* genre, const char* part, const char* about,
                 std::array<const char*, 5> modules, Pitch pitch, Cleanup cleanup, Doubles doubles,
                 Macros macros, Values extra = {})
    {
        using namespace Params;
        Preset p;
        p.name = name;
        p.genre = genre;
        p.part = part;
        p.description = about;
        for (size_t i = 0; i < modules.size(); ++i)
            p.modules[i] = modules[i];

        p.values = {
            { retuneSpeed, pitch.retuneMs }, { amount, pitch.amount }, { flexTune, pitch.flex }, { humanize, pitch.humanize },
            { voiceRange, (float) pitch.range },
            { gateRange, cleanup.gateDb }, { plosiveAmount, cleanup.plosive }, { breathAmount, cleanup.breathDb },
            { dblAmount, doubles.amount }, { dblDetune, doubles.detune }, { dblDelay, doubles.delayMs }, { stereoSpread, doubles.spread },
        };
        for (auto& v : extra)
            p.values.push_back (v);

        p.cleanHype = macros.hype;
        p.naturalHardTune = macros.hard;
        p.dryWetSpace = macros.wet;
        return p;
    }

    // Short aliases for the table below.
    constexpr int low = 0, normal = 1, high = 2;
    const char* const none = "";

    std::vector<Preset> buildList()
    {
        using namespace Params;
        const juce::String ducked = dlyDuck;

        return {
            //================================================================ Pop
            make ("Silk Pop", "Pop", "Lead", "Fast, clean tuning that still lets runs through, bright air, steady compression, a short plate.",
                  { "Silk Leveler", "Pop Polish", "Gentle Warmth", "Vocal Plate", none }, { 15, 100, 30, 20 }, { 6, 40, 4 }, {}, { 55, 50, 50 }),
            make ("Radio Ready", "Pop", "Lead", "Medium-fast tuning, a presence lift, firm compression and a short room. Finished and loud.",
                  { "Up Front", "Pop Polish", "Tube Glow", "Small Room", none }, { 18, 100, 20, 10 }, { 6, 50, 4 }, {}, { 60, 50, 48 }),
            make ("Stadium Lead", "Pop", "Lead", "Strong presence, heavy compression, wide doubles and a big hall that ducks under the words.",
                  { "Velvet Wall", "Air Lift", "Tube Glow", "Ballad Hall", none }, { 20, 100, 25, 15 }, { 8, 40, 4 }, { 25, 8, 22, 80 }, { 60, 50, 58 },
                  { { revDuck, 45.0f } }),
            make ("Bright Hook", "Pop", "Hook", "A shiny hook: quick tuning, extra air and sparkle, a light double and a plate.",
                  { "Up Front", "Air Lift", "Sparkle", "Vocal Plate", none }, { 12, 100, 15, 10 }, { 6, 40, 4 }, { 35, 9, 20, 90 }, { 62, 52, 52 }),
            make ("Pop Doubles", "Pop", "Doubles", "Tight, thin-bottomed stacked doubles that sit behind the lead.",
                  { "Stack Glue", "Thin Backing", none, "Small Room", none }, { 10, 100, 10, 0 }, { 8, 50, 6 }, { 70, 10, 24, 100 }, { 50, 55, 50 }),
            make ("Glossy Stack", "Pop", "Background", "Wide, glossy backing vocals with sparkle and a soft hall.",
                  { "Stack Glue", "Thin Backing", "Sparkle", "Ballad Hall", none }, { 15, 100, 20, 10 }, { 8, 40, 6 }, { 60, 12, 26, 100 }, { 52, 50, 60 }),
            make ("Sweet Ballad", "Pop", "Lead", "Gentle tuning that keeps vibrato, warm chest, soft compression and a long hall.",
                  { "Soft Ballad", "Warm Chest", "Gentle Warmth", "Ballad Hall", none }, { 35, 90, 60, 40 }, { 6, 40, 3 }, {}, { 45, 45, 56 }),
            make ("Dance Topline", "Pop", "Hook", "Punchy and bright for club tracks: fast tuning, grit and a wide echo.",
                  { "Punch Lane", "Pop Polish", "Shine and Grit", "Wide Echo", none }, { 8, 100, 10, 5 }, { 6, 50, 4 }, { 20, 8, 20, 100 }, { 65, 58, 52 }),
            make ("Ad-lib Sparkle", "Pop", "Ad-libs", "Airy ad-libs with a light chorus, thrown into a wide echo.",
                  { "Up Front", "Air Lift", "Sparkle", "Wide Echo", "Soft Chorus" }, { 12, 100, 15, 10 }, { 4, 40, 4 }, { 20, 8, 20, 100 }, { 58, 52, 58 }),
            make ("Acoustic Pop", "Pop", "Lead", "Light, natural tuning and compression for acoustic songs, in a small room.",
                  { "Light Touch", "Clean Low End", "Gentle Warmth", "Small Room", none }, { 30, 90, 50, 30 }, { 6, 40, 3 }, {}, { 48, 45, 48 }),

            //================================================================ R&B
            make ("Velvet R&B", "R&B", "Lead", "Slower tuning with lots of Flex and Humanize, warm EQ, smooth compression, a dark hall.",
                  { "Silk Leveler", "Warm Chest", "Tube Glow", "Night Hall", none }, { 40, 95, 70, 50 }, { 6, 40, 4 }, {}, { 50, 45, 54 }),
            make ("Breezy Motion", "R&B", "Lead", "Smooth R&B lead: medium tuning that keeps runs, warm low-mids, soft reverb and a ducked eighth-note delay.",
                  { "Full Body", "Warm Chest", "Gentle Warmth", "Ballad Hall", none }, { 25, 100, 55, 30 }, { 6, 40, 4 }, {}, { 52, 50, 54 },
                  { { dlyNote, note8th }, { dlyMix, 12.0f }, { ducked, 60.0f } }),
            make ("Smooth Runs", "R&B", "Lead", "Made for runs and riffs: high Flex keeps every turn, a smooth top and a vocal plate.",
                  { "Soft Ballad", "Smooth Top", "Tube Glow", "Vocal Plate", none }, { 30, 95, 80, 40 }, { 6, 40, 4 }, {}, { 50, 45, 52 }),
            make ("Late Night", "R&B", "Lead", "Dark and warm: vintage tone, tape warmth and a night hall.",
                  { "Warm Pressure", "Dark Vintage", "Vintage Reel", "Night Hall", none }, { 25, 100, 50, 30 }, { 6, 40, 4 }, {}, { 50, 50, 56 }),
            make ("Silk Harmonies", "R&B", "Background", "Soft stacked harmonies with gentle tuning and a warm hall.",
                  { "Stack Glue", "Thin Backing", "Gentle Warmth", "Ballad Hall", none }, { 20, 100, 40, 20 }, { 8, 40, 6 }, { 55, 10, 24, 100 }, { 48, 50, 60 }),
            make ("Neo Soul", "R&B", "Lead", "Loose, human tuning, warm chest, tape colour and a small room.",
                  { "Light Touch", "Warm Chest", "Vintage Reel", "Small Room", none }, { 60, 80, 80, 60 }, { 4, 40, 2 }, {}, { 45, 40, 48 }),
            make ("Slow Jam Hook", "R&B", "Hook", "A full, polished hook with a soft chorus, a light double and a plate.",
                  { "Full Body", "Pop Polish", "Tube Glow", "Vocal Plate", "Soft Chorus" }, { 20, 100, 40, 20 }, { 6, 40, 4 }, { 30, 9, 22, 90 }, { 55, 50, 55 }),
            make ("Honey Doubles", "R&B", "Doubles", "Warm, close doubles glued under the lead.",
                  { "Stack Glue", "Warm Chest", none, "Tight Ambience", none }, { 15, 100, 30, 10 }, { 8, 40, 6 }, { 75, 9, 22, 100 }, { 50, 50, 50 }),
            make ("Falsetto Air", "R&B", "Lead", "For high falsetto lines: the High voice range, extra air and sparkle.",
                  { "Silk Leveler", "Air Lift", "Sparkle", "Vocal Plate", none }, { 25, 100, 50, 30, high }, { 6, 30, 3 }, {}, { 55, 50, 55 }),
            make ("Quiet Storm Ad-libs", "R&B", "Ad-libs", "Soft ad-libs that melt into a long wash.",
                  { "Soft Ballad", "Smooth Top", "Tube Glow", "Dream Wash", none }, { 25, 100, 50, 30 }, { 4, 40, 4 }, { 15, 8, 20, 100 }, { 48, 50, 62 }),

            //================================================================ Hip-Hop
            make ("Rap Upfront", "Hip-Hop", "Lead", "A loud, dry, upfront rap vocal with light tuning and a bit of edge.",
                  { "Rap Upfront", "Rap Presence", "Edge", none, none }, { 60, 50, 60, 40 }, { 8, 60, 6 }, {}, { 58, 45, 40 }),
            make ("Boom Bap Lead", "Hip-Hop", "Lead", "Classic, punchy and a little vintage, in a small room.",
                  { "Up Front", "Rap Presence", "Vintage Reel", "Small Room", none }, { 80, 30, 80, 50 }, { 8, 60, 6 }, {}, { 55, 40, 44 }),
            make ("Punchy Verse", "Hip-Hop", "Lead", "Fast attack compression and presence for clear, hard-hitting verses.",
                  { "Punch Lane", "Rap Presence", "Edge", "Tight Ambience", none }, { 70, 40, 70, 40 }, { 8, 60, 6 }, {}, { 60, 45, 44 }),
            make ("Hype Ad-libs", "Hip-Hop", "Ad-libs", "Crunchy, squashed ad-libs with a slap-back.",
                  { "Parallel Squash", "Rap Presence", "Hard Crunch", "Slap Back", none }, { 20, 60, 30, 10 }, { 6, 60, 4 }, { 30, 9, 18, 100 }, { 65, 50, 50 }),
            make ("Radio Rap", "Hip-Hop", "Lead", "Polished and bright for radio-style rap: firmer tuning, grit and shine.",
                  { "Rap Upfront", "Pop Polish", "Shine and Grit", "Small Room", none }, { 30, 50, 40, 20 }, { 8, 60, 6 }, {}, { 60, 48, 44 }),
            make ("Chorus Stack", "Hip-Hop", "Hook", "A doubled, polished hook with a wide echo.",
                  { "Stack Glue", "Pop Polish", "Tube Glow", "Wide Echo", none }, { 12, 100, 20, 10 }, { 6, 50, 4 }, { 50, 9, 22, 100 }, { 55, 52, 52 }),
            make ("Gang Vocals", "Hip-Hop", "Background", "A crowd of voices: section stack, squashed and wide in a big room.",
                  { "Parallel Squash", "Thin Backing", "Edge", "Big Room", "Section Stack" }, { 30, 60, 40, 20 }, { 8, 60, 6 }, { 70, 14, 28, 100 }, { 60, 50, 55 }),
            make ("Lo-Fi Bars", "Hip-Hop", "Lead", "Warm, dusty and lo-fi: tape heat and an old cassette.",
                  { "Warm Pressure", "Dark Vintage", "Lo-Fi Heat", "Small Room", "Old Cassette" }, { 80, 30, 80, 50 }, { 8, 60, 6 }, {}, { 50, 40, 46 }),
            make ("Phone Verse", "Hip-Hop", "Ad-libs", "A telephone voice for intros, skits and call-outs.",
                  { "Up Front", "Thin Backing", none, "Slap Back", "Phone Call" }, { 60, 40, 60, 30 }, { 6, 60, 4 }, {}, { 55, 45, 48 }),
            make ("Doubled Bars", "Hip-Hop", "Doubles", "A tight, punchy double for verses.",
                  { "Rap Upfront", "Rap Presence", "Edge", none, none }, { 60, 40, 60, 30 }, { 8, 60, 6 }, { 80, 6, 18, 100 }, { 58, 45, 40 }),

            //================================================================ Trap
            make ("Trap Lead", "Trap", "Lead", "Fast tuning, a tight low cut, punchy compression, saturation and a ducked quarter-note delay.",
                  { "Punch Lane", "Clean Low End", "Edge", "Wide Echo", none }, { 5, 100, 10, 5 }, { 8, 60, 6 }, {}, { 60, 58, 52 },
                  { { dlyNote, noteQuarter }, { dlyPingPong, 0.0f }, { ducked, 70.0f } }),
            make ("Pluto Mode", "Trap", "Lead", "The hardest tuning (0 ms, no flex), a darker top, heavy compression, a long ducked delay and dark reverb.",
                  { "Rap Upfront", "Dark Vintage", "Tube Glow", "Night Hall", none }, { 0, 100, 0, 0 }, { 8, 60, 6 }, {}, { 60, 75, 55 },
                  { { dlyNote, noteHalf }, { dlyMix, 15.0f }, { ducked, 70.0f } }),
            make ("Slime Architecture", "Trap", "Lead", "Hard tuning with the High voice range for yelps and slides, thick saturation, doubler width and a ducked delay.",
                  { "Up Front", "Rap Presence", "Thick Harmonics", "Wide Echo", none }, { 0, 100, 0, 0, high }, { 8, 60, 6 }, { 45, 10, 22, 100 }, { 62, 70, 54 },
                  { { ducked, 65.0f } }),
            make ("Melodic Trap", "Trap", "Hook", "A smooth, tuned melodic hook with a light double and a plate.",
                  { "Velvet Wall", "Pop Polish", "Tube Glow", "Vocal Plate", none }, { 5, 100, 20, 10 }, { 6, 50, 4 }, { 30, 9, 22, 90 }, { 58, 60, 54 }),
            make ("Ad-lib Yelps", "Trap", "Ad-libs", "High, crunchy ad-libs, hard-tuned and thrown into an echo.",
                  { "Parallel Squash", "Thin Backing", "Hard Crunch", "Wide Echo", none }, { 0, 100, 0, 0, high }, { 6, 60, 4 }, { 25, 10, 20, 100 }, { 62, 70, 58 }),
            make ("Cold Hook", "Trap", "Hook", "A cold, bright, tightly tuned hook in a dark hall.",
                  { "Up Front", "Air Lift", "Edge", "Night Hall", none }, { 3, 100, 5, 0 }, { 6, 50, 4 }, { 20, 8, 20, 100 }, { 60, 65, 55 }),
            make ("Drill Verse", "Trap", "Lead", "Hard and forward with a slap-back; tuned but not robotic.",
                  { "Rap Upfront", "Rap Presence", "Shine and Grit", "Slap Back", none }, { 10, 80, 20, 10 }, { 8, 60, 6 }, {}, { 62, 55, 46 }),
            make ("Trap Doubles", "Trap", "Doubles", "Wide, hard-tuned doubles behind the lead.",
                  { "Stack Glue", "Thin Backing", "Edge", none, none }, { 0, 100, 0, 0 }, { 8, 60, 6 }, { 85, 10, 24, 100 }, { 55, 65, 45 }),
            make ("Dark Trap Choir", "Trap", "Background", "A dark, vintage stack of voices in a big wash.",
                  { "Stack Glue", "Dark Vintage", "Vintage Reel", "Dream Wash", none }, { 5, 100, 10, 5 }, { 8, 50, 6 }, { 70, 14, 28, 100 }, { 50, 60, 65 }),
            make ("Space Trap", "Trap", "Lead", "Floaty trap lead: almost hard tuning, drifting motion and a long wash.",
                  { "Punch Lane", "Smooth Top", "Tube Glow", "Dream Wash", "Drift" }, { 2, 100, 5, 0 }, { 8, 50, 6 }, {}, { 56, 65, 62 }),

            //================================================================ Hard Tune
            make ("Hard Tune", "Hard Tune", "Lead", "The plain robotic setting: 0 ms, no flex, no humanize, and little else added.",
                  { none, none, none, none, none }, { 0, 100, 0, 0 }, {}, {}, { 50, 50, 50 }),
            make ("Robot Lead", "Hard Tune", "Lead", "Fully robotic and upfront, with polish and edge.",
                  { "Up Front", "Pop Polish", "Edge", "Small Room", none }, { 0, 100, 0, 0 }, { 6, 50, 4 }, {}, { 58, 100, 48 }),
            make ("Glide Steps", "Hard Tune", "Lead", "Hard steps between notes with a full, warm body and a plate.",
                  { "Full Body", "Pop Polish", "Tube Glow", "Vocal Plate", none }, { 0, 100, 0, 0 }, { 6, 50, 4 }, {}, { 55, 80, 52 }),
            make ("Cyber Hook", "Hard Tune", "Hook", "A robotic hook with a slow phaser, grit and a wide echo.",
                  { "Punch Lane", "Air Lift", "Shine and Grit", "Wide Echo", "Slow Phase" }, { 0, 100, 0, 0 }, { 6, 50, 4 }, { 35, 10, 22, 100 }, { 60, 85, 55 }),
            make ("Metal Choir", "Hard Tune", "Background", "A stack of robotic voices, wide in a big room.",
                  { "Stack Glue", "Thin Backing", "Edge", "Big Room", "Section Stack" }, { 0, 100, 0, 0 }, { 8, 50, 6 }, { 60, 14, 28, 100 }, { 55, 80, 58 }),
            make ("Chrome Doubles", "Hard Tune", "Doubles", "Tight, polished, hard-tuned doubles.",
                  { "Stack Glue", "Pop Polish", none, "Tight Ambience", none }, { 0, 100, 0, 0 }, { 8, 50, 6 }, { 80, 10, 22, 100 }, { 55, 80, 50 }),
            make ("Digital Ad-libs", "Hard Tune", "Ad-libs", "Crunchy, high, robotic ad-libs over a walkie-talkie and a slap-back.",
                  { "Parallel Squash", "Rap Presence", "Hard Crunch", "Slap Back", "Walkie Talkie" }, { 0, 100, 0, 0, high }, { 6, 60, 4 }, {}, { 62, 85, 50 }),
            make ("Dance Robot", "Hard Tune", "Hook", "Bright, sparkling robot hook for dance tracks.",
                  { "Up Front", "Pop Polish", "Sparkle", "Wide Echo", none }, { 0, 100, 0, 0 }, { 6, 50, 4 }, { 25, 9, 20, 100 }, { 65, 85, 54 }),
            make ("Retro Synth Voice", "Hard Tune", "Lead", "A warm, dark, cassette-coloured robot voice.",
                  { "Warm Pressure", "Dark Vintage", "Vintage Reel", "Clean Digital", "Old Cassette" }, { 0, 100, 0, 0 }, { 6, 50, 4 }, {}, { 52, 80, 50 }),
            make ("Low Robot", "Hard Tune", "Lead", "Hard tuning for deep voices: the Low voice range and thick harmonics.",
                  { "Full Body", "Warm Chest", "Thick Harmonics", "Small Room", none }, { 0, 100, 0, 0, low }, { 8, 60, 6 }, {}, { 55, 80, 48 }),

            //================================================================ Dream
            make ("Airy Vocals", "Dream", "Lead", "Gentle tuning, a big air shelf, light compression, wide doubles and a long, bright reverb.",
                  { "Light Touch", "Air Lift", "Sparkle", "Ballad Hall", none }, { 30, 95, 40, 30 }, { 6, 40, 3 }, { 30, 10, 24, 100 }, { 52, 45, 62 },
                  { { revDecay, 3.6f } }),
            make ("Dark Melody", "Dream", "Hook", "Firm tuning, a low-pass to darken, a big dark reverb and a ducked delay.",
                  { "Velvet Wall", "Dark Vintage", "Tube Glow", "Night Hall", none }, { 12, 100, 20, 10 }, { 6, 50, 4 }, {}, { 50, 55, 60 },
                  { { dlyNote, noteQuarter }, { dlyMix, 12.0f }, { ducked, 60.0f } }),
            make ("Cloud Lead", "Dream", "Lead", "Soft and floating, with a smooth top and a long wash.",
                  { "Soft Ballad", "Smooth Top", "Gentle Warmth", "Dream Wash", none }, { 25, 95, 50, 30 }, { 6, 40, 3 }, {}, { 48, 45, 60 }),
            make ("Shoegaze Haze", "Dream", "Lead", "Warm, wobbly and washed out: tape wobble into a huge space.",
                  { "Warm Pressure", "Dark Vintage", "Vintage Reel", "Dream Wash", "Wobble Tape" }, { 30, 90, 50, 30 }, { 6, 40, 3 }, { 20, 12, 24, 100 }, { 48, 45, 70 }),
            make ("Ether Pads", "Dream", "Background", "Backing voices turned into a soft pad: chorus, doubles and a long wash.",
                  { "Stack Glue", "Thin Backing", "Sparkle", "Dream Wash", "Soft Chorus" }, { 20, 100, 30, 20 }, { 8, 40, 6 }, { 70, 14, 28, 100 }, { 48, 50, 75 }),
            make ("Floating Hook", "Dream", "Hook", "Airy hook with a slow drift and a wide echo.",
                  { "Silk Leveler", "Air Lift", "Sparkle", "Wide Echo", "Drift" }, { 15, 100, 30, 20 }, { 6, 40, 4 }, { 25, 10, 22, 100 }, { 54, 50, 60 }),
            make ("Dream Doubles", "Dream", "Doubles", "Wide, detuned doubles that shimmer in a hall.",
                  { "Stack Glue", "Air Lift", none, "Ballad Hall", none }, { 15, 100, 30, 20 }, { 8, 40, 6 }, { 80, 14, 26, 100 }, { 50, 50, 58 }),
            make ("Whisper Verse", "Dream", "Lead", "Close and breathy: breaths left in, air on top and a plate.",
                  { "Light Touch", "Air Lift", "Gentle Warmth", "Vocal Plate", none }, { 35, 90, 60, 40 }, { 4, 40, 0 }, {}, { 50, 45, 55 }),
            make ("Echo Ad-libs", "Dream", "Ad-libs", "Ad-libs that phase and echo off into the distance.",
                  { "Up Front", "Thin Backing", "Sparkle", "Wide Echo", "Slow Phase" }, { 15, 100, 20, 10 }, { 4, 40, 4 }, {}, { 55, 50, 65 }),
            make ("Night Drive", "Dream", "Lead", "Dark, warm and moving: a little drift into a night hall.",
                  { "Full Body", "Dark Vintage", "Tube Glow", "Night Hall", "Drift" }, { 18, 100, 30, 20 }, { 6, 50, 4 }, {}, { 52, 52, 58 }),

            //================================================================ Natural
            make ("Studio Natural", "Natural", "Lead", "Light, slow tuning, small EQ moves, gentle compression and a small room.",
                  { "Light Touch", "Clean Low End", none, "Small Room", none }, { 60, 70, 80, 60 }, { 6, 40, 3 }, {}, { 45, 40, 48 }),
            make ("Barely There", "Natural", "Lead", "The lightest touch: slow, partial tuning and almost nothing else.",
                  { "Light Touch", none, none, none, none }, { 120, 50, 100, 80 }, { 4, 30, 2 }, {}, { 45, 35, 45 }),
            make ("Live Room", "Natural", "Lead", "A live, roomy sound: mud cut, warmth and a bigger room.",
                  { "Silk Leveler", "Mud Cut", "Gentle Warmth", "Big Room", none }, { 50, 80, 70, 50 }, { 6, 40, 3 }, {}, { 48, 42, 52 }),
            make ("Singer-Songwriter", "Natural", "Lead", "Warm and honest: loose tuning, warm chest and a small room.",
                  { "Soft Ballad", "Warm Chest", "Gentle Warmth", "Small Room", none }, { 70, 70, 90, 60 }, { 6, 40, 3 }, {}, { 45, 40, 48 }),
            make ("Choir Blend", "Natural", "Background", "Gentle tuning and a soft hall to blend a group of voices.",
                  { "Stack Glue", "Thin Backing", none, "Ballad Hall", none }, { 50, 80, 70, 50 }, { 8, 40, 6 }, { 40, 10, 24, 100 }, { 45, 40, 58 }),
            make ("Natural Doubles", "Natural", "Doubles", "Light, close doubles that stay natural.",
                  { "Stack Glue", "Clean Low End", none, "Small Room", none }, { 50, 80, 60, 40 }, { 8, 40, 6 }, { 65, 6, 20, 90 }, { 45, 40, 48 }),
            make ("Gospel Lift", "Natural", "Lead", "A big, soulful lead: keeps every run, full body and a hall.",
                  { "Full Body", "Pop Polish", "Tube Glow", "Ballad Hall", none }, { 45, 85, 85, 50 }, { 6, 40, 3 }, {}, { 55, 40, 55 }),
            make ("Front Porch", "Natural", "Lead", "A warm, open country-style vocal with a slap-back.",
                  { "Light Touch", "Mud Cut", "Vintage Reel", "Slap Back", none }, { 60, 75, 80, 50 }, { 6, 40, 3 }, {}, { 48, 40, 50 }),
            make ("Rock Grit", "Natural", "Lead", "A gritty rock vocal: light tuning, presence and edge.",
                  { "Up Front", "Rap Presence", "Edge", "Small Room", none }, { 80, 50, 90, 50 }, { 6, 50, 3 }, {}, { 60, 40, 48 }),
            make ("Soft Harmony", "Natural", "Hook", "A soft, smooth harmony hook with a light double and a plate.",
                  { "Soft Ballad", "Smooth Top", "Gentle Warmth", "Vocal Plate", none }, { 50, 80, 70, 50 }, { 6, 40, 3 }, { 30, 8, 22, 90 }, { 48, 42, 54 }),
        };
    }
}

namespace
{
    // Bright presets (after listening tests on a real recording, 2026-12-17):
    // with the default de-ess threshold the de-esser trimmed the top all the
    // time on a dark (phone) recording, so these came out darker than the
    // recording. A higher threshold keeps it on the "s" sounds only
    // (about 0.5 dB on average instead of 3).
    const juce::StringArray& brightPresets()
    {
        static const juce::StringArray names { "Silk Pop", "Bright Hook", "Glossy Stack", "Dance Topline", "Ad-lib Sparkle",
                                               "Falsetto Air", "Radio Rap", "Cold Hook", "Dance Robot", "Airy Vocals",
                                               "Floating Hook", "Whisper Verse" };
        return names;
    }
    constexpr float brightDeEssThresholdDb = -33.0f;

    // The three airiest presets sit in a lot of reverb, which softens the
    // top, so they get more Presence (band 4) and Air (band 5) than Air Lift.
    const juce::StringArray& extraAirPresets()
    {
        static const juce::StringArray names { "Airy Vocals", "Floating Hook", "Whisper Verse" };
        return names;
    }

    // Level match: Output Gain (dB) per preset so every preset plays at about
    // the same loudness (integrated loudness, LUFS), measured on a sung
    // recording with tests/PresetAuditionM12.cpp. Comparing presets is then
    // fair: a louder preset always sounds "better". Since 2026-12-18 the
    // target is about 2 LU above the dry recording (-15.5 LUFS on Shayne's
    // -17.6 LUFS take), so a preset sounds finished and a little louder than
    // the raw vocal, as vocal plugins usually do (Shayne's request; it was
    // the median preset, about 1 dB below the dry vocal). Measured with Auto
    // Level and Comp Auto Makeup on (after M12c): the trims take the makeup
    // into account, so a preset loads as loud as before on a normal take, and
    // a quiet take now comes out at the same level. Re-run the tool and this
    // table after changing any preset.
    float levelMatchDb (const juce::String& name)
    {
        static const std::map<juce::String, float> trims {
            { "Silk Pop", 1.9f },
            { "Radio Ready", 1.5f },
            { "Stadium Lead", -2.8f },
            { "Bright Hook", 1.7f },
            { "Pop Doubles", 0.8f },
            { "Glossy Stack", 0.9f },
            { "Sweet Ballad", 0.7f },
            { "Dance Topline", 2.1f },
            { "Ad-lib Sparkle", 4.8f },
            { "Acoustic Pop", 3.1f },
            { "Velvet R&B", 0.3f },
            { "Breezy Motion", -0.6f },
            { "Smooth Runs", 1.4f },
            { "Late Night", 0.0f },
            { "Silk Harmonies", 1.0f },
            { "Neo Soul", 1.4f },
            { "Slow Jam Hook", 3.3f },
            { "Honey Doubles", -1.8f },
            { "Falsetto Air", 1.1f },
            { "Quiet Storm Ad-libs", 0.6f },
            { "Rap Upfront", -0.7f },
            { "Boom Bap Lead", 1.0f },
            { "Punchy Verse", 1.2f },
            { "Hype Ad-libs", -2.9f },
            { "Radio Rap", -0.4f },
            { "Chorus Stack", 0.5f },
            { "Gang Vocals", 2.4f },
            { "Lo-Fi Bars", -2.0f },
            { "Phone Verse", 2.2f },
            { "Doubled Bars", -2.3f },
            { "Trap Lead", 1.1f },
            { "Pluto Mode", -1.3f },
            { "Slime Architecture", 2.5f },
            { "Melodic Trap", -0.9f },
            { "Ad-lib Yelps", -1.8f },
            { "Cold Hook", 1.2f },
            { "Drill Verse", -0.8f },
            { "Trap Doubles", -0.1f },
            { "Dark Trap Choir", -2.3f },
            { "Space Trap", 4.3f },
            { "Hard Tune", 1.7f },
            { "Robot Lead", 2.3f },
            { "Glide Steps", 0.8f },
            { "Cyber Hook", 3.3f },
            { "Metal Choir", 4.6f },
            { "Chrome Doubles", -0.5f },
            { "Digital Ad-libs", 1.0f },
            { "Dance Robot", 2.3f },
            { "Retro Synth Voice", 0.6f },
            { "Low Robot", -0.2f },
            { "Airy Vocals", 1.6f },
            { "Dark Melody", -1.6f },
            { "Cloud Lead", 0.7f },
            { "Shoegaze Haze", -0.8f },
            { "Ether Pads", 2.5f },
            { "Floating Hook", 4.0f },
            { "Dream Doubles", -1.4f },
            { "Whisper Verse", 2.1f },
            { "Echo Ad-libs", 5.0f },
            { "Night Drive", 2.5f },
            { "Studio Natural", 3.1f },
            { "Barely There", 2.0f },
            { "Live Room", 2.1f },
            { "Singer-Songwriter", 0.9f },
            { "Choir Blend", 1.5f },
            { "Natural Doubles", 0.1f },
            { "Gospel Lift", 0.7f },
            { "Front Porch", 2.9f },
            { "Rock Grit", 1.0f },
            { "Soft Harmony", 1.1f },
        };
        const auto it = trims.find (name);
        return it == trims.end() ? 0.0f : it->second;
    }

    // Presets whose sound is the compression itself start with the
    // Compression knob higher than 50 (Shayne, 2026-12-18: "maybe it should
    // start at like 50 ... unless that's the effect we are going for").
    float loadCompIntensityFor (const juce::String& name)
    {
        static const juce::StringArray squash { "Hype Ad-libs", "Gang Vocals", "Ad-lib Yelps", "Digital Ad-libs" };
        static const juce::StringArray upfront { "Rap Upfront", "Doubled Bars", "Punchy Verse", "Radio Rap", "Boom Bap Lead",
                                                 "Trap Lead", "Pluto Mode", "Drill Verse", "Rock Grit", "Radio Ready", "Stadium Lead" };
        if (squash.contains (name))
            return 100.0f;
        return upfront.contains (name) ? 75.0f : 50.0f;
    }

    std::vector<Preset> build()
    {
        auto list = buildList();
        for (auto& preset : list)
        {
            preset.loadCompIntensity = loadCompIntensityFor (preset.name);
            if (brightPresets().contains (preset.name))
                preset.values.push_back ({ Params::dsThresh, brightDeEssThresholdDb });
            if (extraAirPresets().contains (preset.name))
            {
                preset.values.push_back ({ Params::eqBandParamId (3, "Gain"), 3.5f });
                preset.values.push_back ({ Params::eqBandParamId (4, "Gain"), 7.0f });
            }
            if (const float trim = levelMatchDb (preset.name); trim != 0.0f)
                preset.values.push_back ({ Params::outGain, trim });
        }
        return list;
    }
}

const juce::StringArray& genres()
{
    static const juce::StringArray g { "Pop", "R&B", "Hip-Hop", "Trap", "Hard Tune", "Dream", "Natural" };
    return g;
}

const juce::StringArray& parts()
{
    static const juce::StringArray p { "Lead", "Hook", "Doubles", "Ad-libs", "Background" };
    return p;
}

const std::vector<Preset>& all()
{
    static const std::vector<Preset> list = build();
    return list;
}

std::vector<std::pair<juce::String, float>> explicitValues (const Preset& preset)
{
    std::map<juce::String, float> values;
    std::vector<juce::String> order;
    auto set = [&] (const juce::String& id, float v)
    {
        if (values.find (id) == values.end())
            order.push_back (id);
        values[id] = v;
    };

    // Module presets: their own named values (the rest of each group goes to
    // its defaults like everything else absent here), and their module On.
    for (int g = 0; g < ModulePresets::numGroups; ++g)
    {
        const auto group = static_cast<ModulePresets::Group> (g);
        const auto& wanted = preset.modules[(size_t) g];
        if (wanted.isEmpty())
            continue;

        const auto& list = ModulePresets::presets (group);
        for (const auto& modulePreset : list)
        {
            if (modulePreset.name != wanted)
                continue;
            for (const auto& [id, v] : modulePreset.values)
                set (id, v);
            break;
        }
    }

    // Dynamics presets other than Start Fresh put Compression at 100% unless
    // they name it (ModulePresets' rule); Start Fresh leaves the default.
    for (const auto& [id, v] : preset.values)
        set (id, v);

    set (Params::macroCleanHype, preset.cleanHype);
    set (Params::macroNaturalHardTune, preset.naturalHardTune);
    set (Params::macroDryWetSpace, preset.dryWetSpace);

    std::vector<std::pair<juce::String, float>> result;
    for (const auto& id : order)
        result.push_back ({ id, values[id] });
    return result;
}
}
