# Usage Guide

This guide covers every feature of the esports-team-name-generator library. For a quick overview, see the [README](../README.md). For the data and how names are drawn, see [Data and Method](data.md). For the full API reference, run `doxygen Doxyfile` from the repository root and open `doc/api/html/index.html`.

[TOC]

<!-- GitHub-rendered TOC (Doxygen uses [TOC] above instead) -->
<ul>
<li><a href="#quick-start">Quick Start</a></li>
<li><a href="#installation">Installation</a></li>
<li><a href="#loading-resources">Loading Resources</a></li>
<li><a href="#one-team">One Team</a></li>
<li><a href="#the-result">The Result</a></li>
<li><a href="#divisions">Divisions</a></li>
<li><a href="#a-league">A League</a></li>
<li><a href="#real-names-is_real-and-get_tag">Real Names, is_real and get_tag</a></li>
<li><a href="#seeding-and-deterministic-generation">Seeding and Deterministic Generation</a></li>
<li><a href="#extending-data">Extending Data</a></li>
<li><a href="#replay-and-json">Replay and JSON</a></li>
<li><a href="#compiled-in-data">Compiled-in Data</a></li>
<li><a href="#thread-safety">Thread Safety</a></li>
<li><a href="#batch-generation">Batch Generation</a></li>
<li><a href="#error-reference">Error Reference</a></li>
</ul>

## Quick Start

```cpp
#include <dasmig/esportsteamgen.hpp>
#include <iostream>

int main()
{
    auto& gen = dasmig::estg::instance();
    const auto team = gen.get_team();
    std::cout << '[' << team.tag << "] " << team.full_name << '\n'; // e.g. [CG] Cold Gust Gaming

    // A league of 16 for a game's ranking: no two names or tags alike.
    for (const auto& t : gen.get_league({.count = 16}))
    {
        std::cout << to_string(t.tier) << "  [" << t.tag << "] " << t.short_name << '\n';
    }
}
```

## Installation

Copy `dasmig/esportsteamgen.hpp`, `dasmig/core.hpp` and the `dasmig/core/` directory into your include path, keeping them together. Supply `resources/` next to the program, or define `DASMIG_ESPORTS_TEAM_NAME_EMBED` to compile the `lite` tier in.

## Loading Resources

`instance()` loads the `lite` tier on first use (or `full` if there is no `lite`), from the compiled-in copy or from the first of `resources/`, `../resources`, `esports-team-name-generator/resources` and `../esports-team-name-generator/resources` that has it.

```cpp
dasmig::estg gen;                                          // an empty, independent instance
bool ok = gen.load(dasmig::dataset::full);                 // false when the tier is not found
gen.load(std::filesystem::path{"path/to/resources/lite"}); // a directory holding shapes.tsv
gen.has_data();
```

Each `load` replaces the data and every layer loaded before. The two tiers draw the same shapes and words; `full` has more places for club names (see [Data and Method](data.md#tiers)).

## One Team

```cpp
auto t = gen.get_team();                 // a challenger team of a drawn region
auto u = gen.get_team({}, 1234);         // deterministic; does not touch the instance engine

dasmig::esports_team_request r;
r.country = "BR";                        // Brazil: the Americas, Portuguese local words
r.tier = dasmig::team_tier::elite;       // the top 30's shapes: more acronyms, digits, sponsors
auto br = gen.get_team(r);
```

Every field of `esports_team_request` is optional:

| Field | Unset | Given |
| --- | --- | --- |
| `country` | no country | ISO alpha-2, any case: sets the region by Valve's rule (an African country draws from Asia) and the local language |
| `region` | the country's, else drawn: Europe 58%, Americas 28%, Asia 14% | `europe`, `americas` or `asia` |
| `language` | English, with the region's (or country's) local language for some local and joke names; a club's words are those of its town's country | forces the words: `en`, `la`, `pt`, `es`, `ja`, `ru`, `pl`, `zh`; only shapes with words in it are drawn |
| `tier` | `challenger` | `elite` (top 30), `pro` (31 to 100), `challenger` (101 to 250), `amateur` |
| `shape` | drawn by region and tier | forces one of the 13 shapes |
| `sponsors`, `clubs` | `true` | `false` leaves the sponsor or club shape out |
| `jokes` | joke names at the tier's measured share (3% elite to 30% amateur) | `false` leaves them out |
| `parent`, `parent_tag`, `division` | a main team | a division (below) |
| `max_length` | 20 code points | the longest short name, at least 3 |
| `tag_length` | drawn by the lengths of the Majors' codes (2, 3 or 4 letters), longer when the shorter tags are taken | 2 to 5 |
| `taken` | nothing | names and tags already in your world, refused like real ones |

The shapes, with names the library drew:

| Shape | Examples |
| --- | --- |
| `word` | Crown, Haven, GRIT, BANSHEES |
| `compound` | Cold Gust, Lunar Cranes, ApexSurge |
| `coined` | Belnyx, Primalis, RHYZYR |
| `acronym` | RSL (full name: Royal Shoguns Legion), CFG (Cosmic Foxes Gaming) |
| `alphanumeric` | L7, D10, 6Arcon, 9Stratiq |
| `latin` | Ex Nihilo, Virtus Audax, Fulmen |
| `the_group` | The Elders, The Raiders |
| `heritage` | Hellenic Monarch, Gobi Hunter, Khans |
| `local` | Tormenta, KAMINARI, ŻELAZO, Os Patinhos |
| `sponsor` | Winplex, Megabet, Vega.gg |
| `club` | Ribeirão Preto (Esporte Clube Ribeirão Preto), FC Takeo |
| `phrase` | Against the Tide, Second Wind, Rise Above |
| `joke` | Benched Dads, Five Strangers, Frame Drops, premium students |

## The Result

```cpp
t.short_name; // "Cold Gust": as a scoreboard or a ranking shows it
t.full_name;  // "Cold Gust Gaming": the organisation, or the short name alone (65% of real ones)
t.tag;        // "CG": 2 to 5 characters
t.shape;      // team_shape::compound
t.region;     // team_region::europe
t.language;   // "en"
t.tier;       // team_tier::challenger
t.division;   // team_division::main
t.parent;     // the main team's short name, for a division
t.symbol;     // "wind": the emblem symbol of the word drawn, if it has one (below)
t.letters;    // false: true for a name of letters and digits alone, "SFG" or "L7" (below)
t.evidence;   // where each part comes from (below)
std::string s = t; // the full name; operator<< streams it too
```

Casing is part of the style and is drawn: as written, all capitals ("VOLTARIS"), all lower case ("friends") or internal capitals ("VexX"), by shape and tier as the standings have them. The tag keeps the name's letters in capitals.

`evidence` says where each part comes from: `shape` is `"measured"` (the standings' shares) or `"request"` when forced; `words` is `"curated"`; `full_name` is `"measured"` (the Majors' organisations) or `"curated"` (a template's own full name, as an acronym's expansion); `tag` is `"curated"` (rules whose shares were measured on the Majors' codes).

`symbol` is the emblem symbol of the word the name was drawn from, a key of `symbols.tsv` ("wolf" for "Iron Wolves", "Lobos" or "Ookami"), so a game can give the team an emblem that matches its name without reading the name. A name of several words takes its head's symbol, the last word that has one ("Storm Hawks" is `hawk`, "Iron Forge" `hammer`); an acronym takes its expansion's ("SFG", Storm Falcons Gaming, is `falcon`). Names with no such word have none: abstract nouns ("Legacy"), coined words, letters and digits, sponsors and clubs, and every joke name, which has no emblem. A division has its main team's. `symbol_family("wolf")` gives the symbol's family (`"canine"`), for a game that falls back to it. The symbol is read from the draw, never drawn, so it changes no name.

`letters` is true when the short name is made only of letters and digits, as its template drew it: every acronym ("SFG"), and the letters-and-digits names drawn from letter and digit slots alone ("L7", "9z", "K44", "1337"). A name with a word in it is not, even with digits ("9Wolves", "7 Kings"), and no other shape is. It comes from the template, never from reading the name, so a game can give such a team a lettermark. A division has its main team's. Like the symbol, it changes no name.

`to_string(team_region)`, `to_string(team_tier)`, `to_string(team_shape)` and `to_string(team_division)` give the lower-case names used in JSON; `parse_team_region`, `parse_team_tier`, `parse_team_shape` and `parse_team_division` read them back.

## Divisions

```cpp
dasmig::esports_team_request a;
a.division = dasmig::team_division::academy;
auto academy = gen.get_team(a, 5);       // an academy of the main team get_team({}, 5) gives
academy.parent;                          // that team's short name

a.parent = "Kestrel";                    // or of a team of your own
auto k = gen.get_team(a);                // "Kestrel Academy" [KEA], "Kestrel Young" [KESY], "Squires" [KESA]

a.division = dasmig::team_division::female;
auto fe = gen.get_team(a);               // "Kestrel fe" [KESfe], "Kestrel W" [KESW], "Empresses" [KESF]

a.division = dasmig::team_division::former;
auto ex = gen.get_team(a);               // "ex-Kestrel" [ex-KES]
```

A game that already tagged the parent gives that tag, and the division's tag is built on it rather than on one drawn from the parent's name. The name is drawn as without it:

```cpp
a.division = dasmig::team_division::academy;
a.parent_tag = "KST";                    // 2 to 5 letters and digits, only with a parent
auto ka = gen.get_team(a);               // "Kestrel Academy" [KSTA], "Kestrel NXT" [KSTN], "Cubs" [KSTA]
```

The suffixes have the standings' shares: an academy is "Academy" about half the time, else "Junior", "NXT", "Talent", "Young" and the like, or a name of its own; a women's team is "fe" most of the time, else "W", "Impact" or a name of its own; a former roster is always "ex-". The division's tag is the parent's tag with the division's mark, the parent's part cut to keep it within 5 characters ("SHAMANS fe" [SHAfe]); a former roster's "ex-" comes on top. A division with a name of its own keeps the parent's tag. A `parent` must not be a real team's name.

## A League

```cpp
auto league = gen.get_league({.count = 16, .academies = 0.25}, 2026);
```

`get_league` draws `count` main teams with no two short names, full names or tags alike (folded, so "Kestrel" and "KESTREL" count as the same), then the academies. Its `league_request` holds:

| Field | Default | Meaning |
| --- | --- | --- |
| `team` | `{}` | each team's request; its tier is set by the league, and its region, when no region or country is given, is drawn |
| `count` | 16 | main teams |
| `region_shares` | the standings' (about 58/28/14) | Europe, Americas, Asia |
| `tier_shares` | one ranking's: 30, 70, 150 and 126 of 376 | elite, pro, challenger, amateur, as counts by the largest remainder |
| `academies` | 0 | extra academy teams, as a share of `count` (0 to 1), of distinct main teams, one tier below their parent |

The main teams come in tier order (elite first), then the academies. Each main team replays with `get_team` and the seed in its `signature()`, with the league's team request and that team's tier and region. A league larger than the request's space can fill (a narrow forced shape and language, say) throws `std::invalid_argument` naming how many it reached.

## Real Names, is_real and get_tag

No result is a real team's name: every short name, full name and tag is checked against about 2,100 real names (the Counter-Strike standings, the Majors, Wikidata's and Wikipedia's esports teams, older teams and aliases, real sponsor brands, Wikidata's bookmakers and gambling companies) and 3,500 real sports clubs that the club shape could make ("FC Haskovo", "Melbourne Football Club"), and redrawn on a match. The check folds case, spaces, punctuation and accents, maps leet digits ("0" to "o", "1" to "i", "3" to "e", ...), strips "Team", "Esports", "Gaming", "Clan", "Club" and "gg", and from six letters refuses a name one letter from a real one (a club only as it is). The library ships hashes of the names, not the names.

```cpp
gen.is_real("Natus Vincere"); // true
gen.is_real("NAVI");          // true: an alias
gen.is_real("Team Vitalty");  // true: one letter from a real name
gen.is_real("Cold Gust");     // false

gen.get_tag("Iron Wolves", 2); // "IW": by the same rules, refusing real tags
gen.get_tag("Kestrel");        // "KST": 3 letters by default
```

Use `is_real` for a name a player types, and `get_tag` to tag it. A list is never complete: a drawn name can still be a team nobody listed or some company's name (see [Known Limitations](data.md#known-limitations)).

## Seeding and Deterministic Generation

- `get_team(request, seed)` and `get_league(request, seed)` give the same result for the same request, seed and data, on every platform, without advancing the instance engine.
- `get_team(request)` draws a fresh seed from the instance engine, initially seeded from system entropy. There are no generator-level `seed()` or `unseed()` controls; for deterministic sequences, keep a `dasmig::core::rng` in the caller and pass its next value as the seed.
- `t.seed()` is the seed a result was generated from: `get_team(request, t.seed())` replays it with the same request and data.
- Every draw (region, shape, words, casing, full-name form, tag) has its own labelled stream of the call seed, so forcing the shape does not move the other draws more than it must.

## Extending Data

The shipped data is a base layer. Each of the fourteen tables can be layered to add, change or remove rows without editing the shipped files; rows are keyed by the table's key columns ([Data and Method](data.md#tables)).

```cpp
using dasmig::esports_team_table;

// Add words: a layer with the same columns as words.tsv.
gen.extend_from_string(esports_team_table::words,
                       "language\tkind\tscope\tword\tweight\n"
                       "en\tcreature\t*\tGoshawks\t1\n",
                       "my words");

// Remove a word: the key columns and disabled = 1.
gen.extend_from_string(esports_team_table::words,
                       "language\tkind\tscope\tword\tdisabled\n"
                       "en\tnoun\t*\tCrown\t1\n",
                       "cleanup");

// A directory of table files, all applied or none.
gen.extend("mods/");
gen.extend("mods/words.tsv", dasmig::core::layer_mode::add); // add mode refuses keys already loaded
```

- Every value in a layer is checked before anything changes. A bad layer throws `dasmig::core::tsv_error` with the file, line and column, and the data stays as it was. A layer that leaves the tables inconsistent (a template using a word kind with no words, a region and tier with no shape, a word standing for a symbol not in `symbols.tsv`) throws `std::invalid_argument` and is not applied.
- `layers(table)` lists what is loaded for a table: source, mode, rows added, replaced and removed, and warnings such as unknown columns.
- A layer of `real.tsv` adds hashes to refuse; `taken` in the request is the simpler way for names of your own world.
- `load(...)` replaces the base and drops every layer.

## Replay and JSON

Every result records the seed and the data it came from:

```cpp
auto t = gen.get_team();
t.signature().seed; // the call seed
t.signature().data; // gen.data_hash() when it was generated
t.to_json();
```

```json
{"short_name":"9Stratiq","full_name":"Team 9Stratiq","tag":"9STR","shape":"alphanumeric","region":"americas",
 "language":"en","tier":"elite","division":"main","parent":null,
 "evidence":{"shape":"measured","words":"curated","full_name":"measured","tag":"curated"},
 "signature":{"seed":"000000000000002a","data":"5fb621b42739b4f1"}}
```

Seeds are strings because JavaScript numbers cannot hold every 64-bit value. `to_json(writer)` writes into an existing `dasmig::core::json_writer`, for composing larger documents.

## Compiled-in Data

Define `DASMIG_ESPORTS_TEAM_NAME_EMBED` before including the header to compile the `lite` tier into the program. `load(dataset::lite)` and `instance()` then use it and need no files. The compiled-in data has the same `data_hash()` as the files, so seeds replay the same either way.

`dasmig/esportsteamgen_data.hpp` is generated from `resources/lite` by `make embed`; CI checks it is up to date.

## Thread Safety

Each `estg` instance is independent. The seeded getters, `get_tag` and `is_real` are const and may be called from several threads at once. Concurrent calls to `get_team(request)` or `get_league(request)` without a seed on the **same** instance require external synchronisation (e.g. a `std::mutex`), as do `load` and `extend`.

## Batch Generation

`get_team_batch` returns a `std::vector`, and `for_each_team` streams the items to a sink in index order without holding the batch.

```cpp
auto& gen = dasmig::estg::instance();
const auto request = dasmig::esports_team_request{};

// 1,000 teams from one batch seed, on four threads, no two short names alike.
auto teams = gen.get_team_batch(request, {.count = 1000, .threads = 4, .unique = dasmig::estg::unique_names()}, 42);

// Item 1 of a batch without a uniqueness rule replays on its own.
auto again = gen.get_team(request, dasmig::core::item_seed(42, 1));

// A million teams to a file as JSON Lines, never all in memory.
std::ofstream out{"teams.jsonl"};
dasmig::core::jsonl_writer lines{out};
gen.for_each_team(request, {.count = 1'000'000, .threads = 0}, 42, lines);
```

- **Item seeds.** Item `i` is exactly `get_team(request, core::item_seed(batch_seed, first + i))`. A range can be generated directly (`first = 1000` starts at item 1000), two batches that follow each other equal one, and the output is the same for any `threads` (0 means the hardware count).
- **Uniqueness.** `estg::unique_names()` keys on the folded short name; an item whose name already appeared is regenerated with a deterministic retry seed, and `std::runtime_error` names the item when the attempts run out. A batch is not a league: its tags may repeat, and its tiers are the request's. For a ranking use `get_league`.
- **Sinks.** `core::jsonl_writer` writes one `to_json()` per line, `core::csv_writer` flattens each result's JSON into dotted columns. Any callable `(std::uint64_t index, esports_team&)` works.
- Batch calls use the same const getters from several threads, which the thread-safety rules above allow; the CI runs the batch tests under ThreadSanitizer.

## Error Reference

| Exception | When |
|-----------|------|
| `std::runtime_error` | Any generation call before data is loaded; 32 attempts all refused (a narrow request with many `taken` names), naming the request; a unique batch out of attempts |
| `dasmig::core::unknown_country_error` (a `std::invalid_argument`) | `country` is not a code in `countries.tsv` |
| `std::invalid_argument` | `max_length` under 3; `tag_length` outside 2 to 5; a `parent` with `division::main`, without letters, or that is a real name; an unknown `language` or one without words for a forced shape; a forced shape that the request also leaves out (`shape = sponsor` with `sponsors = false`); every shape left out; a league request with a division, `academies` outside 0 to 1, shares that are negative or sum to 0, or a `count` the request's space cannot fill; a `parent_tag` without a `parent`, or not 2 to 5 letters and digits; `get_tag` with a length outside 2 to 5 or a name without letters or digits; a layer that leaves the tables inconsistent |
| `dasmig::core::tsv_error` | A malformed table or layer (message gives file, line and column); the data is unchanged |
