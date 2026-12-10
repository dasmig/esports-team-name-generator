# Data and Method

The data in `resources/`, where it comes from and how esports-team-name-generator uses it (rule 6 of the dasmig standard). The sources and their terms are in [`LICENSE_DATA.txt`](../LICENSE_DATA.txt). The design, with every decision and the reasons for it, is `designs/esports-team-name-generator.md` in the dasmig-generators repository.

The library draws fictional team names in the shapes of the Counter-Strike standings. What it measures is how real names are shaped: which shapes, how long, how cased, with which full-name forms and tags, by region and tier. The words themselves are curated. **No real name is shipped**: the real names the library refuses are hashed.

Every part of a result carries an evidence level (`esports_team::evidence`). **Measured**: a share counted on a source (the standings' shapes and casing, the Majors' full-name forms and tag codes). **Curated**: written for this library (the words, templates and tag rules), with shares from the sources where they have them.

## Tiers

| Tier | What it holds |
| --- | --- |
| `lite` | Every table; places for club names: the 25 largest towns of each country. 0.7 MB, and the compiled-in header |
| `full` | The same, with the 150 largest towns of each country |

Both tiers have the same shapes, words, templates and real-name hashes, and pass the validation below the same way.

## Tables

All TSV with a first-line `#` comment naming the source, keyed and layerable (`extend`).

| Table | Key | Columns | Source |
| --- | --- | --- | --- |
| `shapes.tsv` | `region`, `tier`, `shape` | `weight`, `evidence` | **measured**: 761 names of Valve's standings classified by hand into 13 shapes; the region and tier margins multiplied and renormalised, with 0.5 added to each count, since the cells of the full cross are small |
| `casing.tsv` | `shape`, `tier`, `casing` | `weight` | **measured**: as written, all capitals, all lower case or internal capitals ("stylised"), from 656 of the classified names, the product of the shape and tier margins |
| `digits.tsv` | `kind`, `value` | `weight` | **measured**: the digits, letters and numbers of the 42 alphanumeric names of the standings |
| `regions.tsv` | `region`, `key` | `value` | **measured**: each region's share of the standings' teams; the share of its word, local, club and joke names in a local language; and the shares of those languages, with 0.5 added to each language the region has names in (one it has none in is never drawn there) |
| `countries.tsv` | `country` | `region`, `language`, `club_language`, `players`, `evidence` | Valve's region map (`model/util/region.js`, folded into its three regions; an African country to Asia, as the standings count an African player toward the lowest-priority region); the local language (spoken by 20% or more) and the club language (the most spoken, when it is one of the library's) from Unicode CLDR through country-generator; **measured**: `players`, the distinct players of the country in Valve's sample of match data (2023), the weight of its towns in club names (89 countries; one with none has no clubs unless the request names it) |
| `places.tsv` | `country`, `place` | `weight` | GeoNames through city-generator: towns of 15,000 people or more with a name of up to 14 characters and two words, weighted by the square root of the population |
| `tags.tsv` | `kind`, `value` | `weight` | **measured**: the tag rules and lengths of the 99 bracket codes of the 25 Majors' Wikipedia pages (a proxy for the teams' own tags; 11 codes that follow no rule left out); `block`: 43 tags never drawn (curated) |
| `words.tsv` | `language`, `kind`, `scope`, `word` | `weight`, `flags`, `symbol`, `note` | **curated**: 2,223 words in 25 kinds and eight languages (English, Latin, Portuguese, Spanish, Japanese, Russian and Polish in Latin script, Chinese in pinyin), some chosen from nickname-generator's lists; English words over 6 characters weighted down by (6 / length)³, since real names are short; words naming living peoples are left out; `symbol`: the emblem symbol of `symbols.tsv` a word stands for, in any language ("Wolves", "Lobo", "Wilk", "Ookami" and "Lupus" are `wolf`), empty for none, and always empty for joke, sponsor and division words |
| `coined.tsv` | `language`, `part`, `text` | `weight` | **curated**: 104 heads and 47 tails of invented words, read from the coined names of the corpus |
| `templates.tsv` | `shape`, `language`, `scope`, `template` | `full`, `weight` | **curated**: 87 templates over the word kinds, with a full name for the shapes whose full name is not a suffix (an acronym's expansion, a club's full title) |
| `forms.tsv` | `form` | `weight`, `shapes` | **measured**: the full-name forms of the 234 organisations on the 25 Majors' pages: the short name alone 65% (an upper bound, as the pages often shorten), "{} Gaming" 13%, "Team {}" 10%, "{} Esports" 8%, "{} Team" 3%, "{} Clan" 1%; "{} Club" and "{}.gg" from Wikidata's esports teams |
| `divisions.tsv` | `division`, `suffix` | `tag_mark`, `weight` | **measured**: the suffixes of the standings' 43 academy, 36 women's and 34 former rosters ("Academy" 49%, "fe" 72%, "ex-" always) |
| `symbols.tsv` | `symbol` | `family` | **curated**: 148 emblem symbols in 11 families (`canine`, `big_cat`, `beast`, `bird`, `sea`, `crawler`, `myth`, `warrior`, `weapon`, `object`, `nature`), drawn up for csgo-manager's team emblems; a symbol is what an artist draws differently, so a wolf and a fox are two, a wolf and a coyote one |
| `real.tsv` | `kind`, `hash` | | the refuse list (below): 2,115 folded real names and 17,178 one-letter deletions of them, 3,521 real clubs and 221 real tags, as 64-bit FNV-1a hashes |

## Generation Model

One team, in this order, each draw from its own labelled stream of the call seed:

1. **Region and language.** The region from the request, the country, or the standings' shares (Europe 58%, Americas 28%, Asia 14%). The local language from the country, or by the region's shares (Portuguese and Spanish in the Americas; Polish and Russian in Europe; Japanese, Chinese and Russian in Asia; Japanese loanwords everywhere).
2. **Shape** from `shapes.tsv` by region and tier, within what the request allows. The shape is kept while its names are refused, so refusals do not move the shape shares; the last eight of the 32 attempts draw it again.
3. **Short name** from one of the shape's templates and its words, then its **casing** by shape and tier. A word, local or joke name is in the local language at the region's measured rate, else in English. A club's town is of a country of the region, by its players, whose club words are in that language ("FK Kazan" in Russian, "FC Tallinn" in English, as Estonian has no club words here), or of the request's country.
4. **Real-name check** (below) of the short name; on a match, or if it is longer than `max_length`, the next attempt.
5. **Full name**: a template's own (an acronym's expansion, a club's title), or the short name in a form from `forms.tsv`; checked the same way.
6. **Tag** by the rules of `tags.tsv`, at a drawn length: the first letters ("Kestrel" → KES), the initials ("Cold Gust" → CG), the name itself when short ("L7"), the consonants ("Kestrel" → KST) or the first syllables. A tag that is a real team's tag (of the 221 listed), a blocked word, or the caller's is refused and the next rule tried.
7. A **division** takes its parent's short name with a suffix from `divisions.tsv` ("Academy", "fe", "ex-"), or a name of its own, and the parent's tag with the division's mark, the parent's part cut to keep the tag within 5 characters (SHAM + fe: SHAfe; "ex-" is not counted).

A **league** sets each team's tier by the tier shares (largest remainder), draws main teams until the count is filled with no two folded short names, full names or tags alike (each team on its own attempt seed, so it replays with `get_team`), then the academies.

## Real Names

Every short name, full name and tag is checked, always (design decision 1):

- **Folding.** Case, spaces, punctuation and accents removed, digits kept, leet digits mapped ("0" o, "1" i, "3" e, "4" a, "5" s, "7" t), a final "z" read as "s", and the suffix words "Team", "Esports", "Gaming", "Clan", "Club" and "gg" stripped. "FaZe Clan", "FAZE" and "faze" fold the same.
- **Near names.** A folded name of six letters or more one letter (a deletion, insertion or substitution) from a real one is refused, by a symmetric-deletion index of hashes.
- **The list.** The 905 team names of Valve's standings (2024 to November 2026); the English labels of Wikidata's 350 esports teams (all games); the 338 pages of Wikipedia's esports team categories; the teams of the 25 Counter-Strike Majors, from their Wikipedia pages; 208 curated older names and aliases ("mousesports", "Na'Vi") with 116 real sponsor and organiser brands; and the 583 English labels and aliases of Wikidata's bookmakers, online casinos and gambling companies. Folded, 2,115 names.
- **Clubs.** The labels and aliases, in eight languages, of Wikidata's 82,000 sports clubs and teams, kept when a club template makes them of a shipped place: 3,521 clubs ("FC Haskovo", "Melbourne Football Club"), refused as they are, not one letter away.
- **Shipped as hashes**, not names: the library carries no list of trademarks and no text of the share-alike sources. `fold` in the header and `scripts/esportsteamgen_data.py` agree, which the tests check.

## Validation

`scripts/validate_team.py` draws 100,000 teams per region and tier (1.2 million per tier of data) and compares them, by tier and by region, with the 761 classified names: the shapes, words per name, length bands, all capitals, all lower case and digits. A share fails when it misses by more than 3 points **and** by more than three standard errors of the corpus's share (the elite group has 71 names). On 2026-12-07 both tiers pass every group; the largest gaps:

| Group (corpus names) | Largest gaps, drawn / corpus |
| --- | --- |
| elite (71) | all capitals 32% / 35%, word 27% / 28% |
| pro (184) | 5 to 8 characters 51% / 45%, 13 or more 7% / 11% |
| challenger (370) | 13 characters or more 13% / 17%, three words or more 3% / 7% |
| amateur (119) | one word 70% / 79%, two words 26% / 20% |
| Europe (431) | two words 20% / 16%, all capitals 30% / 33% |
| Americas (207) | 5 to 8 characters 47% / 39%, 13 or more 14% / 18% |
| Asia (106) | 9 to 12 characters 33% / 27%, 13 or more 10% / 14% |

Drawn names run a little shorter than real ones at the long end: real teams' longest names are one-off phrases that templates do not reach.

`scripts/check_team.py` renders every template's words and checks that no curated word is a real name and that no template goes over 20 characters without a shorter way out. Of its template draws, 0.1% (compound) to 14% (word) hit a real name or one letter from one, and the runtime redraws them.

Whether the names *sound* like real teams is read by hand: 200 per region, read by the owner before release (design Milestone 5).

## Known Limitations

- **The list is not complete.** A drawn name can still be a team that never ranked and has no page, a company, a product or a word with a meaning somewhere. The list is refreshed with each data release; `taken` and a `real.tsv` layer add names.
- **Club names use real towns**, so a club name can coincide with a real sports club of that town that Wikidata does not list. Use `clubs = false` to leave the shape out.
- **Club towns follow players.** Valve's sample of match data is from 2023 and has no Japanese player, so Japanese towns make clubs only for a team whose country is Japan.
- **Tags are rules.** No open source lists the teams' own tags (Liquipedia does, but its terms do not allow this use, design decision 7); the shares of the rules come from Wikipedia's bracket codes, which are a proxy.
- **Counter-Strike only.** The regions, shares and slang are Counter-Strike's. Other games' teams are shaped alike, mostly.
- **Each classification is one reading.** The 761 shapes were classified by one person; a second reader would move single names, not the shares.
- **Offence.** Joke, heritage and local words were read for offence, no living people or religious group is a name, and 43 tags are blocked; a word that reads badly to you can be removed with a layer.

## Rebuilding the Data

```bash
python scripts/fetch_raw.py          # downloads into raw_data/ (git-ignored), with the organisation's URL in the User-Agent
python scripts/build_data.py         # read_sources.py, prepare_tables.py, check_team.py
python scripts/build_data.py --twice # fails unless a rebuild is byte-identical
python scripts/validate_team.py      # the validation above (needs clang++)
make embed                           # regenerates dasmig/esportsteamgen_data.hpp from resources/lite
```

`fetch_raw.py` reads Valve's standings repository (a sparse clone), Wikidata's query service (esports teams, sports clubs, gambling companies), and Wikipedia's API (the esports team categories and the Majors' pages). The hand classification of the corpus is `scripts/curated/classified.tsv`; the curated words, templates and lists are in `scripts/curated/`.
