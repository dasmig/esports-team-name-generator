# Esports Team Name Generator for C++

> **Requires C++23** (e.g., `-std=c++23` for GCC/Clang, `/std:c++latest` for MSVC).

[![GitHub license](https://img.shields.io/badge/license-MIT-blue.svg)](https://raw.githubusercontent.com/dasmig/esports-team-name-generator/main/LICENSE.MIT)
[![CI](https://github.com/dasmig/esports-team-name-generator/actions/workflows/ci.yml/badge.svg)](https://github.com/dasmig/esports-team-name-generator/actions/workflows/ci.yml)
[![GitHub Releases](https://img.shields.io/github/release/dasmig/esports-team-name-generator.svg)](https://github.com/dasmig/esports-team-name-generator/releases)
[![C++23](https://img.shields.io/badge/standard-C%2B%2B23-blue.svg)](https://en.cppreference.com/w/cpp/23)
[![Header-only](https://img.shields.io/badge/type-header--only-green.svg)](https://github.com/dasmig/esports-team-name-generator#integration)
[![Documentation](https://img.shields.io/badge/docs-GitHub%20Pages-blue.svg)](https://dasmig.github.io/esports-team-name-generator/)

**[API Reference](https://dasmig.github.io/esports-team-name-generator/)** · **[Usage Guide](doc/usage.md)** · **[Data and Method](doc/data.md)** · **[Releases](https://github.com/dasmig/esports-team-name-generator/releases)**

Fictional esports team names, tags and leagues in the shapes of real Counter-Strike teams, never a real one.

## Features

- **Names That Read Like a Ranking**. Short names in the 13 shapes real Counter-Strike teams use (a word, a compound, a coined word, an acronym, letters and digits, Latin, "The ...", a people or myth, a local word, a sponsor, a football club, a phrase, a joke), with the shares of Valve's standings by region and tier: jokes rise from 3% of the top 30 to 30% of amateurs, acronyms and digits mark the elite.

- **Full Names and Tags**. "Cold Gust Gaming", "Team 9Stratiq", "Royal Shoguns Legion" with the Majors' full-name forms, and a 2 to 5 character tag ("CG", "9STR", "RSL") by the rules broadcasts use.

- **Never a Real Team**. Every name and tag is checked against about 2,100 real teams, aliases, sponsor brands and bookmakers, in any spelling ("FaZe", "faze", "Team F4ze") and one letter away, and 3,500 real sports clubs, and redrawn. `is_real()` checks a name a player types; `get_tag()` tags it. Only hashes are shipped, never the names.

- **Emblem Symbols**. Each name reports the symbol its word stands for, in any language ("Iron Wolves", "Lobos" and "Ookami" are a `wolf`), one of 148 in 11 families, so a game can give a team an emblem that matches its name; names of letters and digits alone ("SFG", "L7") are flagged, for a lettermark.

- **Leagues**. `get_league()` fills a ranking of any size with no two names or tags alike, tiers in one ranking's proportions, regions by the standings' shares, and optional academies.

- **Divisions**. Academies ("Kestrel Academy"), women's rosters ("Kestrel fe") and former rosters ("ex-Kestrel") of a drawn team or one of yours, tagged from its tag.

- **Regions and Languages**. Valve's three regions; local words in Portuguese, Spanish, Japanese, Russian, Polish and Chinese; club names with real towns of the countries that play in the region, in their own club words.

- **Deterministic Seeding**. `get_team(request, seed)` gives the same team everywhere, and a forced field leaves the other draws alone.

- **Batch Generation**. Thousands of teams from one seed, on several threads with the same output for any thread count, optionally unique by name, streamed as JSON Lines or CSV.

- **Identical Everywhere**. A seed gives the same result on every compiler, standard library and CPU, checked by known-answer tests.

- **Extensible Data**. TSV layers on top of the shipped tables to add, change or remove words, templates or shares (`extend()`), checked before they are applied.

- **Compiled-in Data**. Define `DASMIG_ESPORTS_TEAM_NAME_EMBED` to build the `lite` tier into the program, for WebAssembly and other builds without files.

## Integration

[`esportsteamgen.hpp`](https://github.com/dasmig/esports-team-name-generator/blob/main/dasmig/esportsteamgen.hpp) is the library [released here](https://github.com/dasmig/esports-team-name-generator/releases). Keep [`core.hpp`](https://github.com/dasmig/esports-team-name-generator/blob/main/dasmig/core.hpp) and the [`core/`](https://github.com/dasmig/esports-team-name-generator/tree/main/dasmig/core) directory ([dasmig-core](https://github.com/dasmig/dasmig-core)) in the same directory. Add

```cpp
#include <dasmig/esportsteamgen.hpp>
```

to the files you want to use it in, and supply the [`resources`](https://github.com/dasmig/esports-team-name-generator/tree/main/resources) folder (or define `DASMIG_ESPORTS_TEAM_NAME_EMBED`).

## Usage

```cpp
#include <dasmig/esportsteamgen.hpp>
#include <iostream>

auto& gen = dasmig::estg::instance(); // loads the lite tier

auto t = gen.get_team();
std::cout << '[' << t.tag << "] " << t.full_name << '\n'; // e.g. [CG] Cold Gust Gaming
std::cout << t.to_json() << '\n';  // {"short_name":...,"full_name":...,"tag":...,...}

dasmig::esports_team_request r;
r.country = "BR";                      // the Americas, Portuguese local words
r.tier = dasmig::team_tier::elite;
auto br = gen.get_team(r, 42);         // the same team everywhere: [9STR] Team 9Stratiq

// A ranking of 16 with four academies: no two names or tags alike.
auto league = gen.get_league({.count = 16, .academies = 0.25});

gen.is_real("Natus Vincere");          // true: the library never draws it
gen.get_tag("Iron Wolves", 2);         // "IW"
```

See the [usage guide](doc/usage.md) for everything else, and [Data and Method](doc/data.md) for the sources, the model and how well it matches the standings.

## Building

```bash
make            # example
make test       # tests
make bench      # benchmarks, results in build/bench.tsv
make test-embed # tests with the lite tier compiled in
make coverage   # code coverage
make lint       # clang-tidy
make docs       # API docs
make embed      # regenerate dasmig/esportsteamgen_data.hpp from resources/lite
```

## Compiler Support

Tested with:
- Clang 18+ (`-std=c++23`)
- GCC 14+ (`-std=c++23`)
- MSVC 19.38+ (`/std:c++latest`)
- Emscripten 3.1.74

## Dependencies

| Dependency | Version | Bundled | Purpose |
|-----------|---------|---------|---------|
| [dasmig-core](https://github.com/dasmig/dasmig-core) | 1.4 | Yes (`core.hpp`, `core/`) | Platform-independent random engine and distributions, data layers, JSON |
| [Catch2](https://github.com/catchorg/Catch2) | 3.x | Yes (amalgamated) | Unit testing |

The data is built from Valve's Counter-Strike standings, Wikidata, Wikipedia, GeoNames and Unicode CLDR; see [`LICENSE_DATA.txt`](LICENSE_DATA.txt). No real team name is shipped.

## Related Libraries

| Library | Description |
|---------|-------------|
| [address-generator](https://github.com/dasmig/address-generator) | Postal addresses with real streets by place |
| [biodata-generator](https://github.com/dasmig/biodata-generator) | Procedural human physical characteristics |
| [birth-generator](https://github.com/dasmig/birth-generator) | Demographically plausible birthdays |
| [city-generator](https://github.com/dasmig/city-generator) | Weighted city selection by population |
| [company-generator](https://github.com/dasmig/company-generator) | Companies by country: industry, size, legal form, name, registration numbers and domain |
| [country-generator](https://github.com/dasmig/country-generator) | Weighted country selection by population |
| [device-generator](https://github.com/dasmig/device-generator) | Devices, browsers, user agents and IP addresses that fit together |
| [email-generator](https://github.com/dasmig/email-generator) | Email addresses in each country's style |
| [entity-generator](https://github.com/dasmig/entity-generator) | ECS-based entity generation |
| [finance-generator](https://github.com/dasmig/finance-generator) | Bank accounts and payment cards in each country's form |
| [id-generator](https://github.com/dasmig/id-generator) | National identity numbers, passports and identity cards that fit a person and a date |
| [interest-generator](https://github.com/dasmig/interest-generator) | Religion, hobbies and favourite media by country, age and sex |
| [name-generator](https://github.com/dasmig/name-generator) | Culturally appropriate full names |
| [nickname-generator](https://github.com/dasmig/nickname-generator) | Gamer-style nicknames |
| [occupation-generator](https://github.com/dasmig/occupation-generator) | Employment status, education and occupation by country, age and sex |
| [persona-generator](https://github.com/dasmig/persona-generator) | Complete characters composed from the other generators |
| [pet-generator](https://github.com/dasmig/pet-generator) | Pets that fit a household and country: species, breed, name, age and microchip |
| [phone-generator](https://github.com/dasmig/phone-generator) | Phone numbers valid in each country's numbering plan |
| [property-generator](https://github.com/dasmig/property-generator) | Homes that fit a household: dwelling type, tenure, rooms, size, age and cost |
| [relationship-generator](https://github.com/dasmig/relationship-generator) | Families around a person: parents, siblings, partners and children |
| [trait-generator](https://github.com/dasmig/trait-generator) | Personality traits with conflicts, synergies and Big Five axes |
| [user-generator](https://github.com/dasmig/user-generator) | Complete user records: account, username, email, phone and address |
| [vehicle-generator](https://github.com/dasmig/vehicle-generator) | Cars and motorcycles with plates and VINs that fit their country and date |
| [weather-generator](https://github.com/dasmig/weather-generator) | Daily weather for any place on land and any date |

## License

This library is released under the [MIT License](https://opensource.org/licenses/MIT).

```
MIT License

Copyright (c) 2026 Diego Dasso Migotto
```
