// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Diego Dasso Migotto

#ifndef DASMIG_ESPORTSTEAMGEN_HPP
#define DASMIG_ESPORTSTEAMGEN_HPP

#include "core.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <ostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>

#ifdef DASMIG_ESPORTS_TEAM_NAME_EMBED
#include "esportsteamgen_data.hpp"
#endif

/// @file esportsteamgen.hpp
/// @brief Esports Team Name Generator library — fictional esports team names, tags and leagues in the shapes of real Counter-Strike teams, never a real one for C++23.
/// @author Diego Dasso Migotto (diegomigotto at hotmail dot com)
/// @see See doc/usage.md for the narrative tutorial.

DASMIG_CORE_REQUIRE(1, 4);

namespace dasmig
{

/// @brief Valve's three regions of the Counter-Strike standings.
enum class team_region : std::uint8_t
{
    europe,   ///< Europe, with the Middle East and North Africa.
    americas, ///< North and South America.
    asia      ///< Asia and Oceania; an African country draws from it too.
};

/// @brief How high a team ranks, by its best global rank.
enum class team_tier : std::uint8_t
{
    elite,      ///< The top 30: established brands, few jokes.
    pro,        ///< 31 to 100.
    challenger, ///< 101 to 250 (the default).
    amateur     ///< Below 250 and unranked: mixes, jokes, friends' teams.
};

/// @brief The shape of a team's short name (design section 5.2).
enum class team_shape : std::uint8_t
{
    word,         ///< A common word: "Crown", "Haven".
    compound,     ///< Two words, or one made of two: "Rare Copper", "IronForge".
    coined,       ///< An invented word: "Belnyx".
    acronym,      ///< Letters, with an expansion as the full name: "IWG".
    alphanumeric, ///< Letters and digits: "K7", "9 Ravens".
    latin,        ///< A Latin phrase: "Lupus Invictus".
    the_group,    ///< "The ...": "The Nomads".
    heritage,     ///< A people, an empire or a myth of the region: "Baltic Legion".
    local,        ///< A word of a local language: "Garra", "Kaze".
    sponsor,      ///< Shaped like a betting or tech sponsor, fictional: "Oddsplex".
    club,         ///< Shaped like a football club's section: "Atlético Lages".
    phrase,       ///< A serious phrase: "Into the Rift".
    joke          ///< A joke or meme name: "Tilted Penguins".
};

/// @brief A main team or one of its divisions.
enum class team_division : std::uint8_t
{
    main,    ///< The organisation's main roster.
    academy, ///< Its academy ("Kestrel Academy", "Kestrel NXT").
    female,  ///< Its women's roster ("Kestrel fe").
    former   ///< A roster that left it ("ex-Kestrel").
};

/// @brief The library's tables, for extend() and layers().
enum class esports_team_table : std::uint8_t
{
    shapes,    ///< `shapes.tsv`: shape shares by region and tier.
    casing,    ///< `casing.tsv`: casing shares by shape and tier.
    digits,    ///< `digits.tsv`: digits, letters and numbers of alphanumeric names.
    regions,   ///< `regions.tsv`: region shares and their local languages.
    countries, ///< `countries.tsv`: each country's region, languages and players.
    places,    ///< `places.tsv`: places for club names.
    tags,      ///< `tags.tsv`: tag rules and lengths.
    words,     ///< `words.tsv`: the word lists.
    coined,    ///< `coined.tsv`: heads and tails of coined words.
    templates, ///< `templates.tsv`: the name templates of each shape.
    forms,     ///< `forms.tsv`: full-name forms.
    divisions, ///< `divisions.tsv`: division suffixes and tag marks.
    real,      ///< `real.tsv`: hashes of the real names and tags refused.
    symbols    ///< `symbols.tsv`: the emblem symbols words stand for, and their families.
};

/// @cond INTERNAL
namespace esportsteamgen_detail
{

inline constexpr std::array<std::string_view, 3> region_names{"europe", "americas", "asia"};
inline constexpr std::array<std::string_view, 4> tier_names{"elite", "pro", "challenger", "amateur"};
inline constexpr std::array<std::string_view, 13> shape_names{
    "word",     "compound", "coined", "acronym", "alphanumeric", "latin", "the_group",
    "heritage", "local",    "sponsor", "club",   "phrase",       "joke"};
inline constexpr std::array<std::string_view, 4> division_names{"main", "academy", "female", "former"};
inline constexpr std::array<std::string_view, 4> casing_names{"as_written", "upper", "lower", "stylised"};
inline constexpr std::array<std::string_view, 8> languages{"en", "la", "pt", "es", "ja", "ru", "pl", "zh"};
inline constexpr std::array<std::string_view, 6> local_languages{"pt", "es", "ja", "ru", "pl", "zh"};
inline constexpr std::array<std::string_view, 5> tag_rules{"prefix", "initials", "whole", "consonants", "syllables"};
// Words a full name adds to a short name; dropped before the real-name check (design section 6).
inline constexpr std::array<std::string_view, 9> suffix_words{"team",   "esports", "esport", "e",  "sports",
                                                              "gaming", "clan",    "club",   "gg"};
inline constexpr std::size_t near_min = 6;      // folded length from which one edit away is refused
inline constexpr std::size_t max_attempts = 32; // per team (design section 5.1)
inline constexpr std::size_t tag_attempts = 8;  // per name
inline constexpr std::size_t shape_redraws = 8; // the last attempts that draw the shape again
// Valve's standings of 2026-11-02 ranked 376 teams: 30 elite, 70 pro, 150 challenger, 126 below.
inline constexpr std::array<double, 4> ranking_tier_shares{30.0, 70.0, 150.0, 126.0};

template <std::size_t N>
[[nodiscard]] constexpr std::optional<std::size_t> index_of(const std::array<std::string_view, N>& names,
                                                            std::string_view text) noexcept
{
    for (std::size_t i = 0; i < N; ++i)
    {
        if (names[i] == text) return i;
    }
    return std::nullopt;
}

// -- UTF-8 ------------------------------------------------------------------

struct code_point
{
    char32_t value{0};
    std::size_t length{1};
};

// The code point at byte i; an invalid sequence reads as U+FFFD, one byte long.
[[nodiscard]] constexpr code_point decode(std::string_view s, std::size_t i) noexcept
{
    const auto b0 = static_cast<unsigned char>(s[i]);
    if (b0 < 0x80U) return {.value = b0, .length = 1};
    std::size_t n = 0;
    char32_t c = 0;
    if ((b0 & 0xE0U) == 0xC0U)
    {
        n = 2;
        c = b0 & 0x1FU;
    }
    else if ((b0 & 0xF0U) == 0xE0U)
    {
        n = 3;
        c = b0 & 0x0FU;
    }
    else if ((b0 & 0xF8U) == 0xF0U)
    {
        n = 4;
        c = b0 & 0x07U;
    }
    else
    {
        return {.value = 0xFFFD, .length = 1};
    }
    if (i + n > s.size()) return {.value = 0xFFFD, .length = 1};
    for (std::size_t k = 1; k < n; ++k)
    {
        const auto b = static_cast<unsigned char>(s[i + k]);
        if ((b & 0xC0U) != 0x80U) return {.value = 0xFFFD, .length = 1};
        c = (c << 6U) | (b & 0x3FU);
    }
    return {.value = c, .length = n};
}

inline void encode(std::string& out, char32_t c)
{
    if (c < 0x80U)
    {
        out += static_cast<char>(c);
    }
    else if (c < 0x800U)
    {
        out += static_cast<char>(0xC0U | (c >> 6U));
        out += static_cast<char>(0x80U | (c & 0x3FU));
    }
    else if (c < 0x10000U)
    {
        out += static_cast<char>(0xE0U | (c >> 12U));
        out += static_cast<char>(0x80U | ((c >> 6U) & 0x3FU));
        out += static_cast<char>(0x80U | (c & 0x3FU));
    }
    else
    {
        out += static_cast<char>(0xF0U | (c >> 18U));
        out += static_cast<char>(0x80U | ((c >> 12U) & 0x3FU));
        out += static_cast<char>(0x80U | ((c >> 6U) & 0x3FU));
        out += static_cast<char>(0x80U | (c & 0x3FU));
    }
}

[[nodiscard]] inline std::vector<char32_t> code_points(std::string_view s)
{
    std::vector<char32_t> out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size();)
    {
        const auto cp = decode(s, i);
        out.push_back(cp.value);
        i += cp.length;
    }
    return out;
}

[[nodiscard]] inline std::string to_text(const std::vector<char32_t>& cps)
{
    std::string out;
    out.reserve(cps.size());
    for (const auto c : cps) encode(out, c);
    return out;
}

// Length in code points.
[[nodiscard]] constexpr std::size_t length(std::string_view s) noexcept
{
    std::size_t n = 0;
    for (std::size_t i = 0; i < s.size(); i += decode(s, i).length) ++n;
    return n;
}

// -- Case and accents (Latin-1 Supplement and Latin Extended-A, as Python's str.lower/upper) --

struct cp_pair
{
    char32_t from;
    char32_t to;
};

inline constexpr std::array<cp_pair, 92> lower_table{{{0x00C0, 0x00E0}, {0x00C1, 0x00E1}, {0x00C2, 0x00E2}, {0x00C3, 0x00E3}, {0x00C4, 0x00E4}, {0x00C5, 0x00E5}, {0x00C6, 0x00E6}, {0x00C7, 0x00E7}, {0x00C8, 0x00E8}, {0x00C9, 0x00E9}, {0x00CA, 0x00EA}, {0x00CB, 0x00EB}, {0x00CC, 0x00EC}, {0x00CD, 0x00ED}, {0x00CE, 0x00EE}, {0x00CF, 0x00EF}, {0x00D0, 0x00F0}, {0x00D1, 0x00F1}, {0x00D2, 0x00F2}, {0x00D3, 0x00F3}, {0x00D4, 0x00F4}, {0x00D5, 0x00F5}, {0x00D6, 0x00F6}, {0x00D8, 0x00F8}, {0x00D9, 0x00F9}, {0x00DA, 0x00FA}, {0x00DB, 0x00FB}, {0x00DC, 0x00FC}, {0x00DD, 0x00FD}, {0x00DE, 0x00FE}, {0x0100, 0x0101}, {0x0102, 0x0103}, {0x0104, 0x0105}, {0x0106, 0x0107}, {0x0108, 0x0109}, {0x010A, 0x010B}, {0x010C, 0x010D}, {0x010E, 0x010F}, {0x0110, 0x0111}, {0x0112, 0x0113}, {0x0114, 0x0115}, {0x0116, 0x0117}, {0x0118, 0x0119}, {0x011A, 0x011B}, {0x011C, 0x011D}, {0x011E, 0x011F}, {0x0120, 0x0121}, {0x0122, 0x0123}, {0x0124, 0x0125}, {0x0126, 0x0127}, {0x0128, 0x0129}, {0x012A, 0x012B}, {0x012C, 0x012D}, {0x012E, 0x012F}, {0x0132, 0x0133}, {0x0134, 0x0135}, {0x0136, 0x0137}, {0x0139, 0x013A}, {0x013B, 0x013C}, {0x013D, 0x013E}, {0x013F, 0x0140}, {0x0141, 0x0142}, {0x0143, 0x0144}, {0x0145, 0x0146}, {0x0147, 0x0148}, {0x014A, 0x014B}, {0x014C, 0x014D}, {0x014E, 0x014F}, {0x0150, 0x0151}, {0x0152, 0x0153}, {0x0154, 0x0155}, {0x0156, 0x0157}, {0x0158, 0x0159}, {0x015A, 0x015B}, {0x015C, 0x015D}, {0x015E, 0x015F}, {0x0160, 0x0161}, {0x0162, 0x0163}, {0x0164, 0x0165}, {0x0166, 0x0167}, {0x0168, 0x0169}, {0x016A, 0x016B}, {0x016C, 0x016D}, {0x016E, 0x016F}, {0x0170, 0x0171}, {0x0172, 0x0173}, {0x0174, 0x0175}, {0x0176, 0x0177}, {0x0178, 0x00FF}, {0x0179, 0x017A}, {0x017B, 0x017C}, {0x017D, 0x017E}}};
inline constexpr std::array<cp_pair, 94> upper_table{{{0x00E0, 0x00C0}, {0x00E1, 0x00C1}, {0x00E2, 0x00C2}, {0x00E3, 0x00C3}, {0x00E4, 0x00C4}, {0x00E5, 0x00C5}, {0x00E6, 0x00C6}, {0x00E7, 0x00C7}, {0x00E8, 0x00C8}, {0x00E9, 0x00C9}, {0x00EA, 0x00CA}, {0x00EB, 0x00CB}, {0x00EC, 0x00CC}, {0x00ED, 0x00CD}, {0x00EE, 0x00CE}, {0x00EF, 0x00CF}, {0x00F0, 0x00D0}, {0x00F1, 0x00D1}, {0x00F2, 0x00D2}, {0x00F3, 0x00D3}, {0x00F4, 0x00D4}, {0x00F5, 0x00D5}, {0x00F6, 0x00D6}, {0x00F8, 0x00D8}, {0x00F9, 0x00D9}, {0x00FA, 0x00DA}, {0x00FB, 0x00DB}, {0x00FC, 0x00DC}, {0x00FD, 0x00DD}, {0x00FE, 0x00DE}, {0x00FF, 0x0178}, {0x0101, 0x0100}, {0x0103, 0x0102}, {0x0105, 0x0104}, {0x0107, 0x0106}, {0x0109, 0x0108}, {0x010B, 0x010A}, {0x010D, 0x010C}, {0x010F, 0x010E}, {0x0111, 0x0110}, {0x0113, 0x0112}, {0x0115, 0x0114}, {0x0117, 0x0116}, {0x0119, 0x0118}, {0x011B, 0x011A}, {0x011D, 0x011C}, {0x011F, 0x011E}, {0x0121, 0x0120}, {0x0123, 0x0122}, {0x0125, 0x0124}, {0x0127, 0x0126}, {0x0129, 0x0128}, {0x012B, 0x012A}, {0x012D, 0x012C}, {0x012F, 0x012E}, {0x0131, 0x0049}, {0x0133, 0x0132}, {0x0135, 0x0134}, {0x0137, 0x0136}, {0x013A, 0x0139}, {0x013C, 0x013B}, {0x013E, 0x013D}, {0x0140, 0x013F}, {0x0142, 0x0141}, {0x0144, 0x0143}, {0x0146, 0x0145}, {0x0148, 0x0147}, {0x014B, 0x014A}, {0x014D, 0x014C}, {0x014F, 0x014E}, {0x0151, 0x0150}, {0x0153, 0x0152}, {0x0155, 0x0154}, {0x0157, 0x0156}, {0x0159, 0x0158}, {0x015B, 0x015A}, {0x015D, 0x015C}, {0x015F, 0x015E}, {0x0161, 0x0160}, {0x0163, 0x0162}, {0x0165, 0x0164}, {0x0167, 0x0166}, {0x0169, 0x0168}, {0x016B, 0x016A}, {0x016D, 0x016C}, {0x016F, 0x016E}, {0x0171, 0x0170}, {0x0173, 0x0172}, {0x0175, 0x0174}, {0x0177, 0x0176}, {0x017A, 0x0179}, {0x017C, 0x017B}, {0x017E, 0x017D}, {0x017F, 0x0053}}};

template <std::size_t N>
[[nodiscard]] constexpr char32_t lookup(const std::array<cp_pair, N>& table, char32_t c) noexcept
{
    const auto it = std::ranges::lower_bound(table, c, {}, &cp_pair::from);
    return it != table.end() && it->from == c ? it->to : c;
}

[[nodiscard]] constexpr char32_t to_lower(char32_t c) noexcept
{
    if (c >= U'A' && c <= U'Z') return c + (U'a' - U'A');
    return c < 0x80U ? c : lookup(lower_table, c);
}

[[nodiscard]] constexpr char32_t to_upper(char32_t c) noexcept
{
    if (c >= U'a' && c <= U'z') return c - (U'a' - U'A');
    return c < 0x80U ? c : lookup(upper_table, c);
}

[[nodiscard]] constexpr bool is_ascii_alnum(char32_t c) noexcept
{
    return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || (c >= U'0' && c <= U'9');
}

[[nodiscard]] constexpr bool is_letter(char32_t c) noexcept
{
    return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || (c >= 0xC0U && c <= 0x24FU && c != 0xD7U && c != 0xF7U);
}

struct accent
{
    char32_t from;
    std::string_view base;
};

inline constexpr std::array<accent, 94> accents{{{0x00DF, "s"}, {0x00E0, "a"}, {0x00E1, "a"}, {0x00E2, "a"}, {0x00E3, "a"}, {0x00E4, "a"}, {0x00E5, "a"}, {0x00E6, "ae"}, {0x00E7, "c"}, {0x00E8, "e"}, {0x00E9, "e"}, {0x00EA, "e"}, {0x00EB, "e"}, {0x00EC, "i"}, {0x00ED, "i"}, {0x00EE, "i"}, {0x00EF, "i"}, {0x00F0, ""}, {0x00F1, "n"}, {0x00F2, "o"}, {0x00F3, "o"}, {0x00F4, "o"}, {0x00F5, "o"}, {0x00F6, "o"}, {0x00F8, "o"}, {0x00F9, "u"}, {0x00FA, "u"}, {0x00FB, "u"}, {0x00FC, "u"}, {0x00FD, "y"}, {0x00FE, ""}, {0x00FF, "y"}, {0x0101, "a"}, {0x0103, "a"}, {0x0105, "a"}, {0x0107, "c"}, {0x0109, "c"}, {0x010B, "c"}, {0x010D, "c"}, {0x010F, "d"}, {0x0111, "d"}, {0x0113, "e"}, {0x0115, "e"}, {0x0117, "e"}, {0x0119, "e"}, {0x011B, "e"}, {0x011D, "g"}, {0x011F, "g"}, {0x0121, "g"}, {0x0123, "g"}, {0x0125, "h"}, {0x0127, "h"}, {0x0129, "i"}, {0x012B, "i"}, {0x012D, "i"}, {0x012F, "i"}, {0x0131, "i"}, {0x0133, "ij"}, {0x0135, "j"}, {0x0137, "k"}, {0x013A, "l"}, {0x013C, "l"}, {0x013E, "l"}, {0x0140, "l"}, {0x0142, "l"}, {0x0144, "n"}, {0x0146, "n"}, {0x0148, "n"}, {0x0149, "n"}, {0x014D, "o"}, {0x014F, "o"}, {0x0151, "o"}, {0x0153, "oe"}, {0x0155, "r"}, {0x0157, "r"}, {0x0159, "r"}, {0x015B, "s"}, {0x015D, "s"}, {0x015F, "s"}, {0x0161, "s"}, {0x0163, "t"}, {0x0165, "t"}, {0x0167, "t"}, {0x0169, "u"}, {0x016B, "u"}, {0x016D, "u"}, {0x016F, "u"}, {0x0171, "u"}, {0x0173, "u"}, {0x0175, "w"}, {0x0177, "y"}, {0x017A, "z"}, {0x017C, "z"}, {0x017E, "z"}}};

// The base letters of a lower-case accented letter; empty optional when it has none.
[[nodiscard]] constexpr std::optional<std::string_view> accent_base(char32_t c) noexcept
{
    const auto it = std::ranges::lower_bound(accents, c, {}, &accent::from);
    if (it != accents.end() && it->from == c) return it->base;
    return std::nullopt;
}

// -- Real-name folding (design section 6; scripts/esportsteamgen_data.py's fold) --

/// A name folded for the real-name check: lower case, accents to base letters,
/// suffix words dropped (unless nothing else is left), leet digits to letters,
/// a final z to s, only [a-z0-9] kept.
[[nodiscard]] inline std::string fold(std::string_view name)
{
    std::string text;
    text.reserve(name.size());
    for (std::size_t i = 0; i < name.size();)
    {
        const auto cp = decode(name, i);
        i += cp.length;
        if (cp.value == 0x130U) // Python lowers U+0130 to "i" and a combining dot
        {
            text += "i ";
            continue;
        }
        const auto c = to_lower(cp.value);
        if (c < 0x80U)
        {
            text += static_cast<char>(c);
        }
        else if (const auto base = accent_base(c))
        {
            text += *base;
        }
        else
        {
            text += ' ';
        }
    }
    std::vector<std::string_view> tokens;
    std::size_t start = std::string::npos;
    const std::string_view view = text;
    for (std::size_t i = 0; i <= view.size(); ++i)
    {
        const bool alnum = i < view.size() && is_ascii_alnum(static_cast<unsigned char>(view[i]));
        if (alnum && start == std::string::npos) start = i;
        if (!alnum && start != std::string::npos)
        {
            tokens.push_back(view.substr(start, i - start));
            start = std::string::npos;
        }
    }
    std::string folded;
    for (const auto t : tokens)
    {
        if (!index_of(suffix_words, t)) folded += t;
    }
    if (folded.empty())
    {
        for (const auto t : tokens) folded += t;
    }
    for (auto& ch : folded)
    {
        switch (ch)
        {
        case '0': ch = 'o'; break;
        case '1': ch = 'i'; break;
        case '3': ch = 'e'; break;
        case '4': ch = 'a'; break;
        case '5': ch = 's'; break;
        case '7': ch = 't'; break;
        default: break;
        }
    }
    if (!folded.empty() && folded.back() == 'z') folded.back() = 's';
    return folded;
}

/// A tag folded: ASCII letters and digits, in capitals.
[[nodiscard]] inline std::string fold_tag(std::string_view tag)
{
    std::string out;
    for (const char ch : tag)
    {
        const auto c = static_cast<unsigned char>(ch);
        if (is_ascii_alnum(c)) out += static_cast<char>(c >= 'a' && c <= 'z' ? c - ('a' - 'A') : c);
    }
    return out;
}

/// Names and tags refused: the real list (shipped as hashes) or a caller's.
struct refuse_set
{
    std::unordered_set<std::uint64_t> names;
    std::unordered_set<std::uint64_t> deletions;
    std::unordered_set<std::uint64_t> tags;

    void add_name(std::string_view folded)
    {
        if (folded.empty()) return;
        names.insert(core::fnv1a64(folded));
        if (folded.size() < near_min) return;
        std::string d;
        for (std::size_t i = 0; i < folded.size(); ++i)
        {
            d.assign(folded.substr(0, i));
            d.append(folded.substr(i + 1));
            deletions.insert(core::fnv1a64(d));
        }
    }

    void add_tag(std::string_view folded_tag)
    {
        if (!folded_tag.empty()) tags.insert(core::fnv1a64(folded_tag));
    }

    // Equal to a name, or (from six letters) one edit from one.
    [[nodiscard]] bool refuses(std::string_view folded) const
    {
        if (folded.empty() || (names.empty() && deletions.empty())) return false;
        const auto h = core::fnv1a64(folded);
        if (names.contains(h)) return true;
        if (folded.size() < near_min) return false;
        if (deletions.contains(h)) return true;
        std::string d;
        for (std::size_t i = 0; i < folded.size(); ++i)
        {
            d.assign(folded.substr(0, i));
            d.append(folded.substr(i + 1));
            const auto hd = core::fnv1a64(d);
            if (names.contains(hd) || deletions.contains(hd)) return true;
        }
        return false;
    }

    [[nodiscard]] bool refuses_tag(std::string_view folded_tag) const
    {
        return !folded_tag.empty() && tags.contains(core::fnv1a64(folded_tag));
    }
};

// -- The model built from the tables ----------------------------------------

struct word
{
    std::string text;
    std::string flags;
    std::string symbol; // the emblem symbol it stands for, empty for none
};

struct word_list
{
    std::vector<word> items;
    core::weighted_table<std::size_t> weights;
};

struct part
{
    std::string text;
    bool slot{false};
};

struct name_template
{
    std::string language;
    std::string scope;
    std::vector<part> parts;
    std::vector<part> full;
};

struct template_list
{
    std::vector<name_template> items;
    core::weighted_table<std::size_t> weights;
};

struct form
{
    std::string text;
    std::array<bool, 13> shapes{};
};

struct division_suffix
{
    std::string suffix;
    std::string tag_mark;
};

struct country
{
    std::size_t region{0};
    std::string language;      // the local language of its teams
    std::string club_language; // the language of its clubs' words; empty: the generic ones
    double players{1.0};       // its weight for club towns; 0 leaves it out
};

struct model
{
    bool loaded{false};
    std::array<std::array<core::weighted_table<std::size_t>, 4>, 3> shapes;   // [region][tier] -> shape
    std::array<std::array<std::string, 13>, 3> shape_evidence;                // [region][shape]
    std::array<std::array<core::weighted_table<std::size_t>, 4>, 13> casing;  // [shape][tier] -> casing
    core::weighted_table<char> letters;
    core::weighted_table<char> digits;
    core::weighted_table<std::string> numbers;
    std::array<double, 3> region_weight{};
    std::array<double, 3> local_rate{};
    std::array<std::array<double, 6>, 3> local_share{};
    std::map<std::string, country, std::less<>> countries;
    std::map<std::string, core::weighted_table<std::string>, std::less<>> places;
    std::array<std::vector<std::string>, 3> club_countries; // with places and players, by region
    std::array<double, 5> tag_rule_weight{};
    core::weighted_table<std::size_t> tag_lengths;
    std::unordered_set<std::string> tag_block; // folded tags never drawn
    std::map<std::string, word_list, std::less<>> words; // "language|kind|scope"
    std::map<std::string, std::string, std::less<>> symbol_family; // symbol -> family
    core::weighted_table<std::string> heads;
    core::weighted_table<std::string> tails;
    std::array<template_list, 13> templates;
    std::vector<form> forms;
    core::weighted_table<std::size_t> form_weights;
    std::array<std::vector<division_suffix>, 4> divisions;
    std::array<core::weighted_table<std::size_t>, 4> division_weights;
    refuse_set real;
};

[[nodiscard]] inline std::string word_key(std::string_view language, std::string_view kind, std::string_view scope)
{
    std::string k;
    k.reserve(language.size() + kind.size() + scope.size() + 2);
    k.append(language).append("|").append(kind).append("|").append(scope);
    return k;
}

// "{adjective} {noun}" -> slot, literal, slot. Throws std::invalid_argument on an unclosed brace.
[[nodiscard]] inline std::vector<part> parse_template(std::string_view text)
{
    std::vector<part> parts;
    std::size_t i = 0;
    while (i < text.size())
    {
        const auto open = text.find('{', i);
        if (open == std::string_view::npos)
        {
            parts.push_back({.text = std::string{text.substr(i)}, .slot = false});
            break;
        }
        if (open > i) parts.push_back({.text = std::string{text.substr(i, open - i)}, .slot = false});
        const auto close = text.find('}', open);
        if (close == std::string_view::npos || close == open + 1)
        {
            throw std::invalid_argument("template '" + std::string{text} + "': a '{' without its name and '}'");
        }
        parts.push_back({.text = std::string{text.substr(open + 1, close - open - 1)}, .slot = true});
        i = close + 1;
    }
    return parts;
}

[[nodiscard]] constexpr bool is_vowel(char c) noexcept
{
    switch (c)
    {
    case 'a': case 'e': case 'i': case 'o': case 'u': case 'y':
    case 'A': case 'E': case 'I': case 'O': case 'U': case 'Y': return true;
    default: return false;
    }
}

// A coined word's head and tail join when the join is pronounceable: no two
// vowels together and no three consonants.
[[nodiscard]] inline bool joins(std::string_view head, std::string_view tail) noexcept
{
    if (head.empty() || tail.empty()) return false;
    if (is_vowel(head.back()) && is_vowel(tail.front())) return false;
    std::size_t run = 0;
    for (auto it = head.rbegin(); it != head.rend() && !is_vowel(*it); ++it) ++run;
    for (auto it = tail.begin(); it != tail.end() && !is_vowel(*it); ++it) ++run;
    return run < 3;
}

// The words of a name for its tag: suffix words dropped unless nothing else is
// left; each word as its ASCII letters and digits in capitals (accents to base
// letters); the parts of a single word written in internal capitals.
struct tag_source
{
    std::vector<std::string> words;
    std::vector<std::string> parts; // the words, or a single word's capitalised parts
    std::string letters;            // every word together
};

[[nodiscard]] inline tag_source read_tag_source(std::string_view name)
{
    std::vector<std::vector<char32_t>> raw{{}};
    for (std::size_t i = 0; i < name.size();)
    {
        const auto cp = decode(name, i);
        i += cp.length;
        const auto c = cp.value;
        if (c == U' ' || c == U'.' || c == U'-' || c == U'_' || c == U'/' || c == U'&')
        {
            if (!raw.back().empty()) raw.emplace_back();
        }
        else
        {
            raw.back().push_back(c);
        }
    }
    if (raw.back().empty()) raw.pop_back();

    auto upper_word = [](const std::vector<char32_t>& w)
    {
        std::string out;
        for (const auto c : w)
        {
            if (is_ascii_alnum(c))
            {
                out += static_cast<char>(to_upper(c));
            }
            else if (const auto base = accent_base(to_lower(c)))
            {
                for (const char b : *base) out += static_cast<char>(to_upper(static_cast<unsigned char>(b)));
            }
        }
        return out;
    };

    tag_source s;
    std::vector<std::vector<char32_t>> kept;
    for (const auto& w : raw)
    {
        std::string lower;
        for (const auto c : w) encode(lower, to_lower(c));
        if (!index_of(suffix_words, lower)) kept.push_back(w);
    }
    if (kept.empty()) kept = raw;
    if (kept.size() > 1)
    {
        std::string first;
        for (const auto c : kept.front()) encode(first, to_lower(c));
        if (first == "the") kept.erase(kept.begin());
    }
    for (const auto& w : kept)
    {
        auto u = upper_word(w);
        if (!u.empty()) s.words.push_back(std::move(u));
    }
    for (const auto& w : s.words) s.letters += w;
    if (kept.size() == 1)
    {
        // "FlyQuest" -> Fly, Quest; "100Thieves" -> 100, Thieves. Not for all
        // capitals or all lower case.
        const auto& w = kept.front();
        const bool any_lower = std::ranges::any_of(w, [](char32_t c) { return to_upper(c) != c; });
        const bool any_upper = std::ranges::any_of(w, [](char32_t c) { return to_lower(c) != c; });
        std::vector<std::vector<char32_t>> pieces{{}};
        if (any_lower && any_upper)
        {
            for (std::size_t i = 0; i < w.size(); ++i)
            {
                const bool cap = to_lower(w[i]) != w[i];
                const bool after_lower = i > 0 && to_upper(w[i - 1]) != w[i - 1];
                if (cap && after_lower && !pieces.back().empty()) pieces.emplace_back();
                pieces.back().push_back(w[i]);
            }
        }
        for (const auto& p : pieces)
        {
            auto u = upper_word(p);
            if (!u.empty()) s.parts.push_back(std::move(u));
        }
    }
    else
    {
        s.parts = s.words;
    }
    return s;
}

[[nodiscard]] inline std::string initials(const std::vector<std::string>& parts)
{
    std::string out;
    for (const auto& p : parts)
    {
        if (p.empty()) continue;
        if (p.front() >= '0' && p.front() <= '9')
        {
            for (const char c : p)
            {
                if (c < '0' || c > '9') break;
                out += c;
            }
        }
        else
        {
            out += p.front();
        }
    }
    return out;
}

[[nodiscard]] inline std::string consonants(std::string_view letters, std::size_t n)
{
    if (letters.empty()) return {};
    std::string out(1, letters.front());
    for (std::size_t i = 1; i < letters.size() && out.size() < n; ++i)
    {
        if (!is_vowel(letters[i])) out += letters[i];
    }
    return out.size() == n ? out : std::string{};
}

[[nodiscard]] inline std::string syllables(const std::vector<std::string>& words)
{
    if (words.size() < 2) return {};
    std::string out;
    for (const auto& w : words)
    {
        std::size_t i = 0;
        while (i < w.size() && !is_vowel(w[i])) ++i;
        while (i < w.size() && is_vowel(w[i])) ++i;
        out.append(w.substr(0, std::max<std::size_t>(i, 1)));
    }
    return out;
}

// The candidate tag of each rule (empty when the rule does not apply).
// Natural lengths (the name itself, its initials, its syllables) must equal
// @p n when @p forced.
[[nodiscard]] inline std::array<std::string, 5> tag_candidates(const tag_source& s, std::size_t n, bool forced)
{
    std::array<std::string, 5> c;
    const auto fits = [&](std::size_t len) { return len >= 2 && len <= 5 && (!forced || len == n); };
    if (s.letters.size() > n) c[0] = s.letters.substr(0, n);
    if (s.parts.size() >= 2)
    {
        auto i = initials(s.parts);
        if (fits(i.size())) c[1] = std::move(i);
    }
    if (fits(s.letters.size())) c[2] = s.letters;
    if (s.letters.size() > n) c[3] = consonants(s.letters, n);
    if (auto y = syllables(s.words); y.size() >= 3 && fits(y.size())) c[4] = std::move(y);
    return c;
}

// Further tags for a name whose rules give only refused ones: the first letter
// and n - 1 later letters, in order, the earliest positions first ("Assassins",
// 3: ASS, ASS, ..., ASA). Calls @p accept until it returns true; returns that tag.
template <typename Accept>
[[nodiscard]] std::string first_accepted_subsequence(std::string_view letters, std::size_t n, const Accept& accept)
{
    if (letters.size() < n || n < 2) return {};
    std::vector<std::size_t> pos(n);
    for (std::size_t i = 0; i < n; ++i) pos[i] = i;
    for (std::size_t tries = 0; tries < 512; ++tries)
    {
        std::string tag;
        for (const auto p : pos) tag += letters[p];
        if (accept(tag)) return tag;
        // next combination of positions 1..n-1 (position 0 stays the first letter)
        std::size_t i = n - 1;
        while (i > 0 && pos[i] == letters.size() - n + i) --i;
        if (i == 0) break;
        ++pos[i];
        for (std::size_t j = i + 1; j < n; ++j) pos[j] = pos[j - 1] + 1;
    }
    return {};
}

[[nodiscard]] inline std::string capitalise_first(std::string_view s)
{
    auto cps = code_points(s);
    if (!cps.empty()) cps.front() = to_upper(cps.front());
    return to_text(cps);
}

} // namespace esportsteamgen_detail
/// @endcond

/// @brief The lower-case name of a region, as in the data and JSON.
/// @param r Region.
/// @return `"europe"`, `"americas"` or `"asia"`.
[[nodiscard]] constexpr std::string_view to_string(team_region r) noexcept
{
    return esportsteamgen_detail::region_names.at(static_cast<std::size_t>(r));
}

/// @brief The lower-case name of a tier, as in the data and JSON.
/// @param t Tier.
/// @return `"elite"`, `"pro"`, `"challenger"` or `"amateur"`.
[[nodiscard]] constexpr std::string_view to_string(team_tier t) noexcept
{
    return esportsteamgen_detail::tier_names.at(static_cast<std::size_t>(t));
}

/// @brief The lower-case name of a shape, as in the data and JSON.
/// @param s Shape.
/// @return `"word"`, `"compound"`, ..., `"joke"`.
[[nodiscard]] constexpr std::string_view to_string(team_shape s) noexcept
{
    return esportsteamgen_detail::shape_names.at(static_cast<std::size_t>(s));
}

/// @brief The lower-case name of a division, as in the data and JSON.
/// @param d Division.
/// @return `"main"`, `"academy"`, `"female"` or `"former"`.
[[nodiscard]] constexpr std::string_view to_string(team_division d) noexcept
{
    return esportsteamgen_detail::division_names.at(static_cast<std::size_t>(d));
}

/// @brief Reads a region name written by to_string().
/// @param text Text to read.
/// @return The region, or an empty optional for any other text.
[[nodiscard]] constexpr std::optional<team_region> parse_team_region(std::string_view text) noexcept
{
    const auto i = esportsteamgen_detail::index_of(esportsteamgen_detail::region_names, text);
    return i ? std::optional{static_cast<team_region>(*i)} : std::nullopt;
}

/// @brief Reads a tier name written by to_string().
/// @param text Text to read.
/// @return The tier, or an empty optional for any other text.
[[nodiscard]] constexpr std::optional<team_tier> parse_team_tier(std::string_view text) noexcept
{
    const auto i = esportsteamgen_detail::index_of(esportsteamgen_detail::tier_names, text);
    return i ? std::optional{static_cast<team_tier>(*i)} : std::nullopt;
}

/// @brief Reads a shape name written by to_string().
/// @param text Text to read.
/// @return The shape, or an empty optional for any other text.
[[nodiscard]] constexpr std::optional<team_shape> parse_team_shape(std::string_view text) noexcept
{
    const auto i = esportsteamgen_detail::index_of(esportsteamgen_detail::shape_names, text);
    return i ? std::optional{static_cast<team_shape>(*i)} : std::nullopt;
}

/// @brief Reads a division name written by to_string().
/// @param text Text to read.
/// @return The division, or an empty optional for any other text.
[[nodiscard]] constexpr std::optional<team_division> parse_team_division(std::string_view text) noexcept
{
    const auto i = esportsteamgen_detail::index_of(esportsteamgen_detail::division_names, text);
    return i ? std::optional{static_cast<team_division>(*i)} : std::nullopt;
}

/// @brief What a team call asks for.
///
/// `esports_team_request{}` asks for the defaults: a challenger team of a
/// drawn region. Choices are never stored on the generator, so one call
/// cannot change the next.
struct esports_team_request
{
    /// ISO 3166-1 alpha-2 code, any case: sets the region (Valve's rule; an
    /// African country draws from Asia), the local language and the towns of
    /// club names.
    std::optional<std::string> country{};
    /// The region; unset: the country's, else drawn by the standings' shares.
    std::optional<team_region> region{};
    /// Forces the language of the words: "en", "la", "pt", "es", "ja", "ru",
    /// "pl" or "zh". Only the shapes with words in it are drawn.
    std::optional<std::string> language{};
    team_tier tier{team_tier::challenger}; ///< The shape shares of this tier.
    std::optional<team_shape> shape{};     ///< Forces the shape.
    bool sponsors{true};                   ///< Allows the sponsor shape.
    bool clubs{true};                      ///< Allows the club shape.
    /// Allows joke names: unset draws them at the tier's measured share,
    /// false leaves them out, true is the same as unset.
    std::optional<bool> jokes{};
    /// A team's short name: the result is a division of it. Must not be a
    /// real team's name.
    std::optional<std::string> parent{};
    /// The tag `parent` already has, which its division's tag is built from:
    /// "KST" gives "KSTA" or "KSTfe". Unset, a tag is drawn from `parent`'s
    /// name. Only with `parent`; 2 to 5 letters and digits.
    std::optional<std::string> parent_tag{};
    /// academy, female or former draws a division of `parent`, or of a main
    /// team drawn first (the one `get_team` gives for the same seed).
    team_division division{team_division::main};
    std::size_t max_length{20};             ///< Of the short name, in code points; at least 3.
    std::optional<std::uint8_t> tag_length{}; ///< 2 to 5; unset: drawn.
    /// Short names and tags already in the caller's world, refused like real
    /// ones.
    std::vector<std::string> taken{};
};

/// @brief Where each part of a team comes from.
struct esports_team_evidence
{
    std::string shape;     ///< "measured" (the standings' shares), or "request" when forced.
    std::string words;     ///< "curated".
    std::string full_name; ///< "measured" (the Majors' organisations) or "curated".
    std::string tag;       ///< "curated" (rules measured on the Majors' codes).
};

/// @brief A generated team.
///
/// Converts to std::string (the full name), streams with operator<< and
/// writes JSON with to_json().
class esports_team
{
  public:
    std::string short_name;                     ///< As a scoreboard shows it: "Kestrel".
    std::string full_name;                      ///< The organisation's name: "Kestrel Esports".
    std::string tag;                            ///< Two to five characters ("KST"); a former roster's adds "ex-".
    team_shape shape{team_shape::word};         ///< The short name's shape (of the main team for a division).
    team_region region{team_region::europe};    ///< The region the team plays in.
    std::string language;                       ///< Of the words used: "en", "la", "pt", ...
    team_tier tier{team_tier::challenger};      ///< The tier it was drawn for.
    team_division division{team_division::main}; ///< Main team or division.
    std::optional<std::string> parent;          ///< The main team's short name, for a division.
    /// The emblem symbol of the word the name was drawn from ("wolf" for
    /// "Iron Wolves"), a key of `symbols.tsv`; none for a name with no such
    /// word (coined, letters and digits, sponsors, clubs, jokes). A division
    /// has its main team's.
    std::optional<std::string> symbol;
    /// Whether the short name is made only of letters and digits, as its
    /// template drew it: an acronym ("SFG") or letter and digit slots alone
    /// ("L7", "9z", "K44"); false for a name with a word in it ("9Wolves").
    /// A division has its main team's.
    bool letters{false};
    esports_team_evidence evidence;             ///< Where each part comes from.

    /// @brief The seed this team was generated from.
    /// @return The call seed; get_team(request, seed) with the same request
    ///         and data replays it.
    [[nodiscard]] std::uint64_t seed() const { return _signature.seed; }

    /// @brief The seed and the data this team was generated from.
    /// @return The replay signature; `data` is estg::data_hash().
    [[nodiscard]] const core::seed_signature& signature() const { return _signature; }

    /// @brief The full name.
    /// @return The full name.
    [[nodiscard]] std::string to_string() const { return full_name; }

    /// @brief Write this team as a JSON object.
    /// @param w Writer positioned where a value is allowed.
    void to_json(core::json_writer& w) const
    {
        w.begin_object()
            .field("short_name", short_name)
            .field("full_name", full_name)
            .field("tag", tag)
            .field("shape", dasmig::to_string(shape))
            .field("region", dasmig::to_string(region))
            .field("language", language)
            .field("tier", dasmig::to_string(tier))
            .field("division", dasmig::to_string(division));
        w.key("parent");
        if (parent)
        {
            w.value(*parent);
        }
        else
        {
            w.value(nullptr);
        }
        w.key("symbol");
        if (symbol)
        {
            w.value(*symbol);
        }
        else
        {
            w.value(nullptr);
        }
        w.field("letters", letters);
        w.key("evidence")
            .begin_object()
            .field("shape", evidence.shape)
            .field("words", evidence.words)
            .field("full_name", evidence.full_name)
            .field("tag", evidence.tag)
            .end_object();
        w.key("signature");
        _signature.to_json(w);
        w.end_object();
    }

    /// @brief This team as a JSON document.
    /// @return Compact JSON: short_name, full_name, tag, shape, region,
    ///         language, tier, division, parent, symbol, letters, evidence,
    ///         signature.
    [[nodiscard]] std::string to_json() const
    {
        core::json_writer w;
        to_json(w);
        return w.str();
    }

    /// @brief Implicit conversion to std::string.
    /// @return The full name.
    operator std::string() const // NOLINT(hicpp-explicit-conversions)
    {
        return to_string();
    }

    /// @brief Stream the full name.
    /// @param os Output stream.
    /// @param v The team.
    /// @return The stream.
    friend std::ostream& operator<<(std::ostream& os, const esports_team& v)
    {
        os << v.to_string();
        return os;
    }

  private:
    core::seed_signature _signature;
    friend class estg;
};

/// @brief What a league call asks for.
struct league_request
{
    /// Each team's request. Its tier is replaced by the league's tiers and its
    /// region, when unset (and no country is given), by a drawn one; it must
    /// be for main teams.
    esports_team_request team{};
    std::size_t count{16}; ///< Main teams.
    /// Shares of Europe, the Americas and Asia; unset: the standings' (about
    /// 58/28/14).
    std::optional<std::array<double, 3>> region_shares{};
    /// Shares of elite, pro, challenger and amateur teams, as counts by the
    /// largest remainder; unset: one ranking's (30, 70, 150 and 126 of 376).
    std::optional<std::array<double, 4>> tier_shares{};
    /// Extra academy teams, as a share of `count` (0 to 1), of distinct main
    /// teams, one tier below their parent.
    double academies{0.0};
};

/// @brief Esports Team Name Generator: fictional team names, full names and
///        tags in the shapes of the Counter-Strike standings, never a real one.
///
/// Every draw has its own labelled stream of the call seed (shape, words,
/// casing, form, tag), so output is identical on every compiler and platform.
///
/// Can be used as a singleton via instance() or constructed independently.
///
/// @par Thread safety
/// Each instance is independent. Concurrent calls to the unseeded getters on
/// the **same** instance require external synchronisation; the seeded ones
/// are const.
class estg
{
  public:
    /// @brief Default constructor — creates an empty generator with no data.
    estg() = default;

    estg(const estg&) = delete;                 ///< Not copyable.
    estg& operator=(const estg&) = delete;      ///< Not copyable.
    estg(estg&&) noexcept = default;            ///< Movable.
    estg& operator=(estg&&) noexcept = default; ///< Movable.
    ~estg() = default;                          ///< Destructor.

    /// @brief Access the global singleton instance.
    ///
    /// Loads the `lite` tier (or `full` if `lite` is missing) on first
    /// access, from compiled-in data or an auto-probed `resources/`.
    /// @return The singleton.
    static estg& instance()
    {
        static estg inst{auto_probe_tag{}};
        return inst;
    }

    // -- Generation -------------------------------------------------------

    /// @brief Generate a team. Use esports_team_request{} for the defaults.
    /// @param request What to generate.
    /// @return The team.
    /// @throws std::invalid_argument If the request is invalid (section 9 of
    ///         the design).
    /// @throws std::runtime_error If no data is loaded, or every attempt is
    ///         refused.
    [[nodiscard]] esports_team get_team(const esports_team_request& request = {})
    {
        return get_team(request, draw_seed_());
    }

    /// @brief Generate a team, deterministically.
    /// @param request What to generate.
    /// @param call_seed Seed; the same request, seed and data give the same
    ///        team. Does not touch the instance engine.
    /// @return The team.
    /// @throws std::invalid_argument If the request is invalid.
    /// @throws std::runtime_error If no data is loaded, or every attempt is
    ///         refused.
    [[nodiscard]] esports_team get_team(const esports_team_request& request, std::uint64_t call_seed) const
    {
        require_data_();
        const auto ctx = resolve_(request);
        if (request.division == team_division::main) return make_main_(request, ctx, call_seed);
        const core::rng call{call_seed};
        auto r = call.split("division");
        if (request.parent)
        {
            const auto parent_team = given_parent_(*request.parent, request, ctx, call_seed);
            return make_division_(parent_team, request.division, r, ctx.taken, nullptr, call_seed);
        }
        auto main_request = request;
        main_request.division = team_division::main;
        const auto parent_team = make_main_(main_request, ctx, call_seed);
        return make_division_(parent_team, request.division, r, ctx.taken, nullptr, call_seed);
    }

    /// @brief Generate a league: `count` main teams with no two short names,
    ///        full names or tags alike, and optional academies.
    /// @param request The league.
    /// @return The teams, main teams in tier order (elite first), then the
    ///         academies.
    /// @throws std::invalid_argument If the request is invalid, or the
    ///         request's space cannot fill the count.
    /// @throws std::runtime_error If no data is loaded.
    [[nodiscard]] std::vector<esports_team> get_league(const league_request& request = {})
    {
        return get_league(request, draw_seed_());
    }

    /// @brief Generate a league, deterministically.
    ///
    /// Main team `i` is `get_team(r, seed)` for its own request `r` (the
    /// league's team request with its tier and region set) and the seed
    /// recorded in its signature: core::attempt_seed(call_seed, i, k) for the
    /// first attempt `k` that is unique in the league.
    ///
    /// @param request The league.
    /// @param call_seed Seed of the whole league.
    /// @return The teams.
    /// @throws std::invalid_argument If the request is invalid, or the
    ///         request's space cannot fill the count.
    /// @throws std::runtime_error If no data is loaded.
    [[nodiscard]] std::vector<esports_team> get_league(const league_request& request, std::uint64_t call_seed) const;

    /// @brief A tag for any name (for example one a player typed), by the
    ///        rules of section 5.4: the name itself, its initials, its
    ///        consonants or its first letters, the first that is not a real
    ///        team's tag.
    /// @param name The name.
    /// @param length 2 to 5.
    /// @return The tag in capitals; shorter than @p length when the name has
    ///         fewer letters and digits.
    /// @throws std::invalid_argument If @p length is outside 2 to 5 or the
    ///         name has no letters or digits.
    [[nodiscard]] std::string get_tag(std::string_view name, std::uint8_t length = 3) const;

    /// @brief Whether a name is a real team's, sponsor's or bookmaker's, or one
    ///        letter from one (from six letters, once folded), or a real sports
    ///        club's that the club shape makes, by the list of section 6.
    /// @param name The name, in any case and spelling.
    /// @return True when the library would refuse it.
    [[nodiscard]] bool is_real(std::string_view name) const
    {
        return _model.real.refuses(esportsteamgen_detail::fold(name));
    }

    /// @brief A batch uniqueness rule keyed on the folded short name.
    /// @param attempts Attempts per item, including the first.
    /// @return The rule, for core::batch_options::unique.
    [[nodiscard]] static core::unique_rule unique_names(std::size_t attempts = 100)
    {
        return core::unique_rule::by<esports_team>(
            [](const esports_team& t) { return esportsteamgen_detail::fold(t.short_name); }, attempts);
    }

    // -- Batch generation -------------------------------------------------

    /// @brief Generate a batch of teams from a seed drawn like get_team()
    ///        draws its own.
    /// @param request What every item is generated from.
    /// @param options Count, first index, threads and uniqueness.
    /// @return The teams, in index order.
    [[nodiscard]] std::vector<esports_team> get_team_batch(const esports_team_request& request,
                                                           const core::batch_options& options)
    {
        return get_team_batch(request, options, draw_seed_());
    }

    /// @brief Generate a batch of teams, deterministically.
    ///
    /// Item `i` is exactly `get_team(request, core::item_seed(batch_seed,
    /// options.first + i))`, so an item replays on its own and the output
    /// does not depend on `options.threads`.
    ///
    /// @param request What every item is generated from.
    /// @param options Count, first index, threads and uniqueness (see
    ///        unique_names()).
    /// @param batch_seed Seed of the whole batch.
    /// @return The teams, in index order.
    /// @throws std::invalid_argument If the request or options are invalid.
    /// @throws std::runtime_error If no data is loaded, or a unique batch
    ///         runs out of attempts.
    [[nodiscard]] std::vector<esports_team> get_team_batch(const esports_team_request& request,
                                                           const core::batch_options& options,
                                                           std::uint64_t batch_seed) const
    {
        return core::run_batch(options, batch_seed,
                               [&](std::uint64_t item_seed) { return get_team(request, item_seed); });
    }

    /// @brief Stream a batch of teams to a sink without holding the batch.
    /// @tparam Sink Callable taking `(std::uint64_t, esports_team&)`.
    /// @param request What every item is generated from.
    /// @param options Count, first index, threads and uniqueness.
    /// @param batch_seed Seed of the whole batch.
    /// @param sink Receives the items, in index order.
    template <typename Sink>
    void for_each_team(const esports_team_request& request, const core::batch_options& options,
                       std::uint64_t batch_seed, Sink&& sink) const
    {
        core::for_each_batch(options, batch_seed, [&](std::uint64_t item_seed) { return get_team(request, item_seed); },
                             std::forward<Sink>(sink));
    }

    /// @brief Stream a batch of teams with a batch seed drawn like get_team()
    ///        draws its own.
    /// @tparam Sink Callable taking `(std::uint64_t, esports_team&)`.
    /// @param request What every item is generated from.
    /// @param options Count, first index, threads and uniqueness.
    /// @param sink Receives the items.
    template <typename Sink>
    void for_each_team(const esports_team_request& request, const core::batch_options& options, Sink&& sink)
    {
        for_each_team(request, options, draw_seed_(), std::forward<Sink>(sink));
    }

    // -- Data management --------------------------------------------------

    /// @brief Check whether any data has been loaded.
    /// @return True when the tables are loaded.
    [[nodiscard]] bool has_data() const { return _model.loaded; }

    /// @brief Load data from a resource directory, replacing all data and
    ///        layers loaded before.
    ///
    /// The directory must contain `shapes.tsv`; the other tables are read when
    /// present. A path without `shapes.tsv` is ignored.
    ///
    /// @param dir Directory such as `resources/lite`.
    /// @throws core::tsv_error If a file is malformed; the data is unchanged.
    /// @throws std::invalid_argument If the tables do not fit together.
    void load(const std::filesystem::path& dir)
    {
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec) ||
            !std::filesystem::is_regular_file(dir / file_name_(table::shapes), ec))
        {
            return;
        }
        apply_(read_directory_(dir), core::layer_mode::replace, true);
    }

    /// @brief Load a dataset tier, replacing all data and layers loaded
    ///        before.
    ///
    /// Uses the compiled-in copy when the library is built with
    /// `DASMIG_ESPORTS_TEAM_NAME_EMBED`, otherwise searches `resources/`,
    /// `../resources`, `esports-team-name-generator/resources` and
    /// `../esports-team-name-generator/resources`.
    ///
    /// @param tier The tier.
    /// @return False when the tier was not found.
    /// @throws core::tsv_error If a file is malformed.
    [[nodiscard]] bool load(dataset tier)
    {
        const std::string tier_dir{core::tier_name(tier)};
        const auto marker = tier_dir + "/" + std::string{file_name_(table::shapes)};
        const auto root = core::find_resources(library_name_, marker);
        documents docs;
        for (const auto t : all_tables_)
        {
            docs.at(index_(t)) = core::load_resource(tier_dir + "/" + std::string{file_name_(t)}, embedded_files_(), root);
        }
        if (!docs.at(index_(table::shapes))) return false;
        apply_(std::move(docs), core::layer_mode::replace, true);
        return true;
    }

    /// @brief Add data layers from a directory or a file.
    ///
    /// A directory may hold any of the table files; all are applied together
    /// or, if any fails, none. A file must have one of those names.
    ///
    /// @param path Directory or file.
    /// @param mode How the layers combine with the data loaded before.
    /// @throws core::tsv_error If a file cannot be read or a row is invalid;
    ///         the data is then unchanged.
    /// @throws std::invalid_argument If @p path is a file with another name,
    ///         or the tables no longer fit together.
    void extend(const std::filesystem::path& path, core::layer_mode mode = core::layer_mode::override)
    {
        std::error_code ec;
        if (std::filesystem::is_directory(path, ec))
        {
            apply_(read_directory_(path), mode, false);
            return;
        }
        for (const auto t : all_tables_)
        {
            if (path.filename() == file_name_(t))
            {
                (void)extend(t, core::tsv_document::load(path), mode);
                return;
            }
        }
        throw std::invalid_argument("extend: expected one of the team tables (words.tsv, templates.tsv, ...), got " +
                                    path.filename().string());
    }

    /// @brief Add a data layer to one table.
    ///
    /// Rows are keyed by the table's key columns (see doc/data.md). In the
    /// default override mode a row replaces the loaded row with the same key
    /// and new keys are added; a row with `disabled` set to 1 removes its key.
    ///
    /// @param which The table.
    /// @param doc TSV with that table's columns.
    /// @param mode How the layer combines with the data loaded before.
    /// @return What the layer did (rows added, replaced, removed, warnings).
    /// @throws core::tsv_error If a row is invalid; the data is unchanged.
    /// @throws std::invalid_argument If the tables no longer fit together.
    const core::layer_info& extend(esports_team_table which, core::tsv_document doc,
                                   core::layer_mode mode = core::layer_mode::override)
    {
        documents docs;
        docs.at(index_(which)).emplace(std::move(doc));
        apply_(std::move(docs), mode, false);
        return _tables.at(index_(which)).layers().back();
    }

    /// @brief Add a data layer to one table from TSV text.
    /// @param which The table.
    /// @param text TSV with that table's columns.
    /// @param source Name used in errors.
    /// @param mode How the layer combines with the data loaded before.
    /// @return What the layer did.
    /// @throws core::tsv_error If a row is invalid; the data is unchanged.
    const core::layer_info& extend_from_string(esports_team_table which, std::string_view text, std::string source,
                                               core::layer_mode mode = core::layer_mode::override)
    {
        return extend(which, core::tsv_document::parse(text, std::move(source)), mode);
    }

    /// @brief The layers in effect for one table, in order.
    /// @param which The table.
    /// @return The layer records.
    [[nodiscard]] const std::vector<core::layer_info>& layers(esports_team_table which) const
    {
        return _tables.at(index_(which)).layers();
    }

    /// @brief The family of an emblem symbol, from `symbols.tsv`.
    /// @param symbol A symbol, as esports_team::symbol gives it ("wolf").
    /// @return Its family ("canine"), or nothing for a symbol not in the data.
    [[nodiscard]] std::optional<std::string> symbol_family(std::string_view symbol) const
    {
        const auto it = _model.symbol_family.find(symbol);
        if (it == _model.symbol_family.end()) return std::nullopt;
        return it->second;
    }

    /// @brief Hash of the loaded data, recorded in each result's signature().
    /// @return A hash that changes when any table does; 0 when nothing is
    ///         loaded.
    [[nodiscard]] std::uint64_t data_hash() const
    {
        std::uint64_t h = 0;
        bool any = false;
        for (const auto& t : _tables)
        {
            any = any || !t.layers().empty();
            h = core::hash_combine(h, t.data_hash());
        }
        return any ? h : 0;
    }

  private:
    using table = esports_team_table;
    using model = esportsteamgen_detail::model;
    using refuse_set = esportsteamgen_detail::refuse_set;

    // -- Tables -----------------------------------------------------------

    static constexpr std::string_view library_name_ = "esports-team-name-generator";
    static constexpr std::size_t table_count_ = 14;
    static constexpr std::array<table, table_count_> all_tables_{
        table::shapes, table::casing, table::digits,  table::regions,   table::countries,
        table::places, table::tags,   table::words,   table::coined,    table::templates,
        table::forms,  table::divisions, table::real, table::symbols};

    using documents = std::array<std::optional<core::tsv_document>, table_count_>;
    using tables = std::array<core::layered_table, table_count_>;

    static constexpr std::size_t index_(table t) { return static_cast<std::size_t>(t); }

    static constexpr std::string_view file_name_(table t)
    {
        constexpr std::array<std::string_view, table_count_> names{
            "shapes.tsv", "casing.tsv", "digits.tsv", "regions.tsv",   "countries.tsv", "places.tsv",   "tags.tsv",
            "words.tsv",  "coined.tsv", "templates.tsv", "forms.tsv", "divisions.tsv", "real.tsv",
            "symbols.tsv"};
        return names.at(index_(t));
    }

    static core::table_schema schema_(table t)
    {
        switch (t)
        {
        case table::shapes:
            return {.key = {"region", "tier", "shape"}, .required = {"weight"}, .optional = {"evidence"}};
        case table::casing:
            return {.key = {"shape", "tier", "casing"}, .required = {"weight"}, .optional = {}};
        case table::digits:
            return {.key = {"kind", "value"}, .required = {"weight"}, .optional = {}};
        case table::regions:
            return {.key = {"region", "key"}, .required = {"value"}, .optional = {}};
        case table::countries:
            return {.key = {"country"},
                    .required = {"region"},
                    .optional = {"language", "club_language", "players", "evidence"}};
        case table::places:
            return {.key = {"country", "place"}, .required = {"weight"}, .optional = {}};
        case table::tags:
            return {.key = {"kind", "value"}, .required = {"weight"}, .optional = {}};
        case table::words:
            return {.key = {"language", "kind", "scope", "word"},
                    .required = {"weight"},
                    .optional = {"flags", "symbol", "note"}};
        case table::coined:
            return {.key = {"language", "part", "text"}, .required = {"weight"}, .optional = {}};
        case table::templates:
            return {.key = {"shape", "language", "scope", "template"}, .required = {"weight"}, .optional = {"full"}};
        case table::forms:
            return {.key = {"form"}, .required = {"weight", "shapes"}, .optional = {}};
        case table::divisions:
            return {.key = {"division", "suffix"}, .required = {"tag_mark", "weight"}, .optional = {}};
        case table::real:
            return {.key = {"kind", "hash"}, .required = {}, .optional = {}};
        case table::symbols:
            return {.key = {"symbol"}, .required = {"family"}, .optional = {}};
        }
        return {};
    }

    static tables make_tables_()
    {
        return {core::layered_table{schema_(table::shapes)},    core::layered_table{schema_(table::casing)},
                core::layered_table{schema_(table::digits)},    core::layered_table{schema_(table::regions)},
                core::layered_table{schema_(table::countries)}, core::layered_table{schema_(table::places)},
                core::layered_table{schema_(table::tags)},      core::layered_table{schema_(table::words)},
                core::layered_table{schema_(table::coined)},    core::layered_table{schema_(table::templates)},
                core::layered_table{schema_(table::forms)},     core::layered_table{schema_(table::divisions)},
                core::layered_table{schema_(table::real)},      core::layered_table{schema_(table::symbols)}};
    }

    static documents read_directory_(const std::filesystem::path& dir)
    {
        documents docs;
        for (const auto t : all_tables_)
        {
            const auto file = dir / file_name_(t);
            std::error_code ec;
            if (std::filesystem::is_regular_file(file, ec)) docs.at(index_(t)) = core::tsv_document::load(file);
        }
        return docs;
    }

    void apply_(documents docs, core::layer_mode mode, bool reset)
    {
        tables next = _tables;
        for (const auto t : all_tables_)
        {
            auto& doc = docs.at(index_(t));
            auto& tbl = next.at(index_(t));
            if (!doc)
            {
                if (reset) tbl.clear();
                continue;
            }
            (void)tbl.extend(std::move(*doc), mode, [t](const core::tsv_row& row) { validate_(t, row); });
        }
        auto built = build_model_(next);
        _tables = std::move(next);
        _model = std::move(built);
    }

    // -- Row checks -------------------------------------------------------

    static double weight_(const core::tsv_row& row, std::string_view column)
    {
        const auto v = row.get<double>(column);
        if (!std::isfinite(v) || v < 0.0) throw row.error(column, "must be a non-negative number");
        return v;
    }

    template <std::size_t N>
    static std::size_t key_index_(const core::tsv_row& row, std::string_view column,
                                  const std::array<std::string_view, N>& keys)
    {
        const auto i = esportsteamgen_detail::index_of(keys, row[column]);
        if (!i) throw row.error(column, "unknown value '" + std::string{row[column]} + "'");
        return *i;
    }

    static std::optional<std::uint64_t> parse_hash_(std::string_view text)
    {
        std::uint64_t h = 0;
        if (text.size() != 16) return std::nullopt;
        const auto res = std::from_chars(text.data(), text.data() + text.size(), h, 16);
        if (res.ec != std::errc{} || res.ptr != text.data() + text.size()) return std::nullopt;
        return h;
    }

    static void validate_(table t, const core::tsv_row& row)
    {
        namespace d = esportsteamgen_detail;
        switch (t)
        {
        case table::shapes:
            (void)key_index_(row, "region", d::region_names);
            (void)key_index_(row, "tier", d::tier_names);
            (void)key_index_(row, "shape", d::shape_names);
            (void)weight_(row, "weight");
            break;
        case table::casing:
            (void)key_index_(row, "shape", d::shape_names);
            (void)key_index_(row, "tier", d::tier_names);
            (void)key_index_(row, "casing", d::casing_names);
            (void)weight_(row, "weight");
            break;
        case table::digits:
        {
            const auto kind = row["kind"];
            const auto value = row["value"];
            if (kind == "digit" || kind == "letter")
            {
                if (value.size() != 1 || !d::is_ascii_alnum(static_cast<unsigned char>(value.front())))
                {
                    throw row.error("value", "must be one letter or digit");
                }
            }
            else if (kind != "number")
            {
                throw row.error("kind", "must be digit, letter or number");
            }
            if (value.empty()) throw row.error("value", "must not be empty");
            (void)weight_(row, "weight");
            break;
        }
        case table::regions:
        {
            (void)key_index_(row, "region", d::region_names);
            const auto key = row["key"];
            if (key != "weight" && key != "local_rate" && !d::index_of(d::local_languages, key))
            {
                throw row.error("key", "must be weight, local_rate or a local language");
            }
            (void)weight_(row, "value");
            break;
        }
        case table::countries:
            if (!core::is_alpha2(row["country"])) throw row.error("country", "must be an ISO alpha-2 code");
            (void)key_index_(row, "region", d::region_names);
            for (const auto* col : {"language", "club_language"})
            {
                if (row.has(col) && !row[col].empty() && !d::index_of(d::local_languages, row[col]))
                {
                    throw row.error(col, "must be empty or a local language");
                }
            }
            if (row.has("players") && !row["players"].empty()) (void)weight_(row, "players");
            break;
        case table::places:
            if (row["place"].empty()) throw row.error("place", "must not be empty");
            (void)weight_(row, "weight");
            break;
        case table::tags:
            if (row["kind"] == "rule")
            {
                (void)key_index_(row, "value", d::tag_rules);
            }
            else if (row["kind"] == "length")
            {
                const auto n = row.get<int>("value");
                if (n < 2 || n > 5) throw row.error("value", "must be 2 to 5");
            }
            else if (row["kind"] != "block")
            {
                throw row.error("kind", "must be rule, length or block");
            }
            (void)weight_(row, "weight");
            break;
        case table::words:
        {
            (void)key_index_(row, "language", d::languages);
            if (row["word"].empty()) throw row.error("word", "must not be empty");
            const auto scope = row["scope"];
            if (scope != "*" && !d::index_of(d::region_names, scope)) throw row.error("scope", "must be * or a region");
            const auto flags = row.has("flags") ? row["flags"] : std::string_view{};
            if (row["kind"] == "latin_noun" && flags != "m" && flags != "f" && flags != "n")
            {
                throw row.error("flags", "a Latin noun needs its gender: m, f or n");
            }
            if (row["kind"] == "latin_adj" && std::ranges::count(row["word"], '|') != 2)
            {
                throw row.error("word", "a Latin adjective needs three forms: m|f|n");
            }
            if (row.has("symbol") && !row["symbol"].empty() && !symbol_key_(row["symbol"]))
            {
                throw row.error("symbol", "must be empty or a key of a-z, 0-9 and _");
            }
            (void)weight_(row, "weight");
            break;
        }
        case table::coined:
            if (row["part"] != "head" && row["part"] != "tail") throw row.error("part", "must be head or tail");
            if (row["text"].empty()) throw row.error("text", "must not be empty");
            (void)weight_(row, "weight");
            break;
        case table::templates:
            (void)key_index_(row, "shape", d::shape_names);
            if (row["language"] != "*") (void)key_index_(row, "language", d::languages);
            try
            {
                (void)d::parse_template(row["template"]);
                if (row.has("full")) (void)d::parse_template(row["full"]);
            }
            catch (const std::invalid_argument& e)
            {
                throw row.error("template", e.what());
            }
            (void)weight_(row, "weight");
            break;
        case table::forms:
            if (row["form"].find("{}") == std::string_view::npos) throw row.error("form", "must hold {}");
            for (const auto s : row.list("shapes", ','))
            {
                if (s != "*" && !d::index_of(d::shape_names, s)) throw row.error("shapes", "unknown shape '" + std::string{s} + "'");
            }
            (void)weight_(row, "weight");
            break;
        case table::divisions:
        {
            const auto div = key_index_(row, "division", d::division_names);
            if (div == 0) throw row.error("division", "must be academy, female or former");
            if (row["suffix"].empty()) throw row.error("suffix", "must not be empty");
            if (row["tag_mark"].size() > 3)
            {
                throw row.error("tag_mark", "must be at most 3 characters");
            }
            (void)weight_(row, "weight");
            break;
        }
        case table::real:
            if (row["kind"] != "name" && row["kind"] != "deletion" && row["kind"] != "tag")
            {
                throw row.error("kind", "must be name, deletion or tag");
            }
            if (!parse_hash_(row["hash"])) throw row.error("hash", "must be 16 hex digits");
            break;
        case table::symbols:
            if (!symbol_key_(row["symbol"])) throw row.error("symbol", "must be a key of a-z, 0-9 and _");
            if (!symbol_key_(row["family"])) throw row.error("family", "must be a key of a-z, 0-9 and _");
            break;
        }
    }

    // An emblem symbol or family key: "wolf", "big_cat".
    static bool symbol_key_(std::string_view key)
    {
        return !key.empty() && std::ranges::all_of(key, [](char c)
                                                   { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; });
    }

    // -- Model ------------------------------------------------------------

    static model build_model_(const tables& tbl)
    {
        namespace d = esportsteamgen_detail;
        model m;
        const auto at = [&](table t) -> const core::layered_table& { return tbl.at(index_(t)); };
        if (at(table::shapes).size() == 0) return m;

        std::array<std::array<std::array<double, 13>, 4>, 3> shape_w{};
        for (const auto& row : at(table::shapes).rows())
        {
            const auto r = *d::index_of(d::region_names, row["region"]);
            const auto t = *d::index_of(d::tier_names, row["tier"]);
            const auto s = *d::index_of(d::shape_names, row["shape"]);
            shape_w[r][t][s] = row.get<double>("weight");
            m.shape_evidence[r][s] = row.has("evidence") && !row["evidence"].empty() ? std::string{row["evidence"]}
                                                                                     : std::string{"measured"};
        }
        for (std::size_t r = 0; r < 3; ++r)
        {
            for (std::size_t t = 0; t < 4; ++t)
            {
                for (std::size_t s = 0; s < 13; ++s) m.shapes[r][t].add(s, shape_w[r][t][s]);
                if (!(m.shapes[r][t].total_weight() > 0.0))
                {
                    throw std::invalid_argument(std::format("shapes.tsv: no shape for region {} and tier {}",
                                                            d::region_names[r], d::tier_names[t]));
                }
            }
        }

        std::array<std::array<std::array<double, 4>, 4>, 13> casing_w{};
        for (const auto& row : at(table::casing).rows())
        {
            casing_w[*d::index_of(d::shape_names, row["shape"])][*d::index_of(d::tier_names, row["tier"])]
                    [*d::index_of(d::casing_names, row["casing"])] = row.get<double>("weight");
        }
        for (std::size_t s = 0; s < 13; ++s)
        {
            for (std::size_t t = 0; t < 4; ++t)
            {
                for (std::size_t c = 0; c < 4; ++c) m.casing[s][t].add(c, casing_w[s][t][c]);
            }
        }

        for (const auto& row : at(table::digits).rows())
        {
            const auto kind = row["kind"];
            const auto w = row.get<double>("weight");
            if (kind == "digit") m.digits.add(row["value"].front(), w);
            if (kind == "letter") m.letters.add(row["value"].front(), w);
            if (kind == "number") m.numbers.add(std::string{row["value"]}, w);
        }

        for (const auto& row : at(table::regions).rows())
        {
            const auto r = *d::index_of(d::region_names, row["region"]);
            const auto key = row["key"];
            const auto v = row.get<double>("value");
            if (key == "weight") m.region_weight[r] = v;
            else if (key == "local_rate") m.local_rate[r] = std::min(v, 1.0);
            else m.local_share[r][*d::index_of(d::local_languages, key)] = v;
        }
        if (!(m.region_weight[0] + m.region_weight[1] + m.region_weight[2] > 0.0)) m.region_weight = {1.0, 1.0, 1.0};

        for (const auto& row : at(table::countries).rows())
        {
            m.countries[std::string{row["country"]}] = {
                .region = *d::index_of(d::region_names, row["region"]),
                .language = row.has("language") ? std::string{row["language"]} : std::string{},
                .club_language = row.has("club_language") ? std::string{row["club_language"]} : std::string{},
                .players = row.has("players") && !row["players"].empty() ? row.get<double>("players") : 1.0};
        }
        for (const auto& row : at(table::places).rows())
        {
            m.places[std::string{row["country"]}].add(std::string{row["place"]}, row.get<double>("weight"));
        }
        for (const auto& [code, places] : m.places)
        {
            const auto it = m.countries.find(code);
            if (it != m.countries.end() && it->second.players > 0.0 && places.total_weight() > 0.0)
            {
                m.club_countries[it->second.region].push_back(code);
            }
        }

        for (const auto& row : at(table::tags).rows())
        {
            const auto w = row.get<double>("weight");
            if (row["kind"] == "rule") m.tag_rule_weight[*d::index_of(d::tag_rules, row["value"])] = w;
            else if (row["kind"] == "block") m.tag_block.insert(d::fold_tag(row["value"]));
            else m.tag_lengths.add(static_cast<std::size_t>(row.get<int>("value")), w);
        }
        if (m.tag_lengths.empty() || !(m.tag_lengths.total_weight() > 0.0)) m.tag_lengths.add(3, 1.0);
        if (!(m.tag_rule_weight[0] + m.tag_rule_weight[1] + m.tag_rule_weight[2] + m.tag_rule_weight[3] +
              m.tag_rule_weight[4] > 0.0))
        {
            m.tag_rule_weight[0] = 1.0;
        }

        for (const auto& row : at(table::symbols).rows())
        {
            m.symbol_family.insert_or_assign(std::string{row["symbol"]}, std::string{row["family"]});
        }
        for (const auto& row : at(table::words).rows())
        {
            auto& list = m.words[d::word_key(row["language"], row["kind"], row["scope"])];
            std::string symbol = row.has("symbol") ? std::string{row["symbol"]} : std::string{};
            if (!symbol.empty() && !m.symbol_family.contains(symbol))
            {
                throw std::invalid_argument(std::format("words.tsv: word '{}' stands for symbol '{}', not in symbols.tsv",
                                                        row["word"], symbol));
            }
            list.items.push_back({.text = std::string{row["word"]},
                                  .flags = row.has("flags") ? std::string{row["flags"]} : std::string{},
                                  .symbol = std::move(symbol)});
            list.weights.add(list.items.size() - 1, row.get<double>("weight"));
        }
        for (const auto& row : at(table::coined).rows())
        {
            (row["part"] == "head" ? m.heads : m.tails).add(std::string{row["text"]}, row.get<double>("weight"));
        }

        for (const auto& row : at(table::templates).rows())
        {
            const auto s = *d::index_of(d::shape_names, row["shape"]);
            auto& list = m.templates[s];
            d::name_template nt{.language = std::string{row["language"]},
                                .scope = std::string{row["scope"]},
                                .parts = d::parse_template(row["template"]),
                                .full = row.has("full") ? d::parse_template(row["full"]) : std::vector<d::part>{}};
            for (const auto* parts : {&nt.parts, &nt.full})
            {
                for (const auto& p : *parts)
                {
                    if (!p.slot || is_special_slot_(p.text)) continue;
                    const auto lang = nt.language == "*" ? std::string{"en"} : nt.language;
                    if (!has_kind_(m, lang, p.text) && !has_kind_(m, "en", p.text))
                    {
                        throw std::invalid_argument(std::format("templates.tsv: template '{}' ({}, {}) uses kind '{}', "
                                                                "which has no words",
                                                                row["template"], row["shape"], row["language"], p.text));
                    }
                }
            }
            list.items.push_back(std::move(nt));
            list.weights.add(list.items.size() - 1, row.get<double>("weight"));
        }

        for (const auto& row : at(table::forms).rows())
        {
            d::form f{.text = std::string{row["form"]}};
            for (const auto s : row.list("shapes", ','))
            {
                if (s == "*") f.shapes.fill(true);
                else f.shapes[*d::index_of(d::shape_names, s)] = true;
            }
            m.forms.push_back(std::move(f));
            m.form_weights.add(m.forms.size() - 1, row.get<double>("weight"));
        }

        for (const auto& row : at(table::divisions).rows())
        {
            const auto div = *d::index_of(d::division_names, row["division"]);
            m.divisions[div].push_back({.suffix = std::string{row["suffix"]}, .tag_mark = std::string{row["tag_mark"]}});
            m.division_weights[div].add(m.divisions[div].size() - 1, row.get<double>("weight"));
        }

        for (const auto& row : at(table::real).rows())
        {
            const auto h = *parse_hash_(row["hash"]);
            const auto kind = row["kind"];
            if (kind == "name") m.real.names.insert(h);
            else if (kind == "deletion") m.real.deletions.insert(h);
            else m.real.tags.insert(h);
        }

        m.loaded = std::ranges::any_of(m.templates, [](const auto& l) { return !l.items.empty(); });
        return m;
    }

    static bool is_special_slot_(std::string_view slot)
    {
        return slot == "L" || slot == "l" || slot == "d" || slot == "n" || slot == "coined" || slot == "place";
    }

    static bool has_kind_(const model& m, std::string_view language, std::string_view kind)
    {
        for (const auto scope : {std::string_view{"*"}, std::string_view{"europe"}, std::string_view{"americas"},
                                 std::string_view{"asia"}})
        {
            const auto it = m.words.find(esportsteamgen_detail::word_key(language, kind, scope));
            if (it != m.words.end() && it->second.weights.total_weight() > 0.0) return true;
        }
        return false;
    }

    // -- Requests ---------------------------------------------------------

    struct context
    {
        std::optional<std::size_t> region;      // fixed by the request or its country
        std::string country;                    // upper case, or empty
        std::optional<std::string> language;    // forced
        std::string local_language;             // the country's, or empty
        bool has_country{false};
        refuse_set taken;
    };

    context resolve_(const esports_team_request& request) const
    {
        namespace d = esportsteamgen_detail;
        context ctx;
        if (request.max_length < 3) throw std::invalid_argument("esports_team_request: max_length must be at least 3");
        if (request.tag_length && (*request.tag_length < 2 || *request.tag_length > 5))
        {
            throw std::invalid_argument("esports_team_request: tag_length must be 2 to 5");
        }
        if (request.parent && request.division == team_division::main)
        {
            throw std::invalid_argument("esports_team_request: a parent needs a division (academy, female or former)");
        }
        if (request.parent)
        {
            if (d::fold(*request.parent).empty())
            {
                throw std::invalid_argument("esports_team_request: parent has no letters or digits");
            }
            if (is_real(*request.parent))
            {
                throw std::invalid_argument("esports_team_request: parent '" + *request.parent +
                                            "' is a real team's name, or one letter from one");
            }
        }
        if (request.parent_tag)
        {
            if (!request.parent)
            {
                throw std::invalid_argument("esports_team_request: a parent_tag needs a parent");
            }
            const auto& tag = *request.parent_tag;
            const bool alphanumeric = std::ranges::all_of(tag, [](char c) {
                return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
            });
            if (tag.size() < 2 || tag.size() > 5 || !alphanumeric)
            {
                throw std::invalid_argument("esports_team_request: parent_tag '" + tag +
                                            "' must be 2 to 5 letters and digits");
            }
        }
        if (request.shape)
        {
            const auto s = *request.shape;
            if ((s == team_shape::sponsor && !request.sponsors) || (s == team_shape::club && !request.clubs) ||
                (s == team_shape::joke && request.jokes == false))
            {
                throw std::invalid_argument("esports_team_request: shape " + std::string{to_string(s)} +
                                            " is forced and also left out");
            }
        }
        if (request.country)
        {
            std::string code = *request.country;
            for (auto& c : code) c = static_cast<char>(d::to_upper(static_cast<unsigned char>(c)));
            const auto it = _model.countries.find(code);
            if (it == _model.countries.end()) throw core::unknown_country_error(*request.country);
            ctx.country = code;
            ctx.has_country = true;
            ctx.region = it->second.region;
            ctx.local_language = it->second.language;
        }
        if (request.region) ctx.region = static_cast<std::size_t>(*request.region);
        if (request.language)
        {
            std::string lang = *request.language;
            for (auto& c : lang) c = static_cast<char>(d::to_lower(static_cast<unsigned char>(c)));
            if (!d::index_of(d::languages, lang))
            {
                throw std::invalid_argument("esports_team_request: unknown language '" + *request.language + "'");
            }
            bool any = false;
            for (std::size_t s = 0; s < 13; ++s) any = any || shape_speaks_(s, lang);
            if (!any) throw std::invalid_argument("esports_team_request: no words in language '" + lang + "'");
            if (request.shape && !shape_speaks_(static_cast<std::size_t>(*request.shape), lang))
            {
                throw std::invalid_argument("esports_team_request: shape " + std::string{to_string(*request.shape)} +
                                            " has no words in language '" + lang + "'");
            }
            ctx.language = lang;
        }
        for (const auto& t : request.taken)
        {
            ctx.taken.add_name(d::fold(t));
            ctx.taken.add_tag(d::fold_tag(t));
        }
        return ctx;
    }

    // Whether a shape can be written in a language.
    bool shape_speaks_(std::size_t shape, std::string_view lang) const
    {
        const auto s = static_cast<team_shape>(shape);
        if (s == team_shape::club)
        {
            // Every language but Latin: its own club forms, else the generic ones.
            return lang != "la" && (!_model.club_countries[0].empty() || !_model.club_countries[1].empty() ||
                                    !_model.club_countries[2].empty());
        }
        if (s == team_shape::local) return lang != "en" && lang != "la" && has_kind_(_model, lang, "local");
        return std::ranges::any_of(_model.templates[shape].items,
                                   [&](const auto& t) { return t.language == lang; });
    }

    // -- Drawing names ------------------------------------------------------

    struct draft
    {
        std::string short_name;
        std::string full_name;
        std::string language;
        std::string symbol;
        bool letters{false};
        bool full_from_template{false};
    };

    const esportsteamgen_detail::word* draw_word_(std::string_view lang, std::string_view kind, std::size_t region,
                                                  core::rng& r) const
    {
        namespace d = esportsteamgen_detail;
        for (const auto l : {lang, std::string_view{"en"}})
        {
            for (const auto scope : {d::region_names[region], std::string_view{"*"}})
            {
                const auto it = _model.words.find(d::word_key(l, kind, scope));
                if (it == _model.words.end() || !(it->second.weights.total_weight() > 0.0)) continue;
                return &it->second.items[it->second.weights.pick(r)];
            }
        }
        return nullptr;
    }

    std::string coined_(core::rng& r) const
    {
        std::string head = _model.heads.pick(r);
        std::string tail = _model.tails.pick(r);
        for (std::size_t k = 0; k < 8 && !esportsteamgen_detail::joins(head, tail); ++k) tail = _model.tails.pick(r);
        return head + tail;
    }

    // Fills a template; returns nothing when a slot has no words. `symbol`, when
    // given, gets the emblem symbol of the last word that has one: the head of
    // "Storm Hawks", else an earlier word's ("Iron Forge"). It reads the words
    // drawn and draws nothing.
    std::optional<std::string> fill_(const std::vector<esportsteamgen_detail::part>& parts, std::string_view lang,
                                     std::size_t region, std::string_view place, core::rng& r,
                                     std::string* symbol = nullptr) const
    {
        std::string out;
        std::vector<std::string> used;
        std::size_t gender = 0;
        for (const auto& p : parts)
        {
            if (!p.slot)
            {
                out += p.text;
                continue;
            }
            const auto& k = p.text;
            if (k == "L")
            {
                out += _model.letters.pick(r);
            }
            else if (k == "l")
            {
                out += static_cast<char>(esportsteamgen_detail::to_lower(static_cast<unsigned char>(_model.letters.pick(r))));
            }
            else if (k == "d")
            {
                out += _model.digits.pick(r);
            }
            else if (k == "n")
            {
                out += _model.numbers.pick(r);
            }
            else if (k == "coined")
            {
                out += coined_(r);
            }
            else if (k == "sponsor_tail")
            {
                // "Bet" + "bet" is no name: a tail unlike the text before it.
                const auto before = esportsteamgen_detail::fold(out);
                const esportsteamgen_detail::word* w = nullptr;
                for (std::size_t tries = 0; tries < 4; ++tries)
                {
                    w = draw_word_(lang, k, region, r);
                    if (w == nullptr) return std::nullopt;
                    if (esportsteamgen_detail::fold(w->text) != before) break;
                }
                out += w->text;
            }
            else if (k == "place")
            {
                out += place;
            }
            else
            {
                const esportsteamgen_detail::word* w = nullptr;
                for (std::size_t tries = 0; tries < 4; ++tries)
                {
                    w = draw_word_(lang, k, region, r);
                    if (w == nullptr) return std::nullopt;
                    if (std::ranges::find(used, esportsteamgen_detail::fold(w->text)) == used.end()) break;
                }
                used.push_back(esportsteamgen_detail::fold(w->text));
                if (symbol != nullptr && !w->symbol.empty()) *symbol = w->symbol;
                if (k == "latin_noun")
                {
                    gender = w->flags == "f" ? 1 : w->flags == "n" ? 2 : 0;
                    out += w->text;
                }
                else if (k == "latin_adj")
                {
                    std::string_view forms = w->text;
                    for (std::size_t g = 0; g < gender; ++g) forms = forms.substr(forms.find('|') + 1);
                    out += forms.substr(0, forms.find('|'));
                }
                else
                {
                    out += w->text;
                }
            }
        }
        return out;
    }

    // The language a shape draws its words in, for this team.
    std::string shape_language_(team_shape s, const context& ctx, std::string_view local, std::size_t region,
                                core::rng& r) const
    {
        if (ctx.language) return *ctx.language;
        switch (s)
        {
        case team_shape::latin: return "la";
        case team_shape::local:
            return !local.empty() && has_kind_(_model, local, "local") ? std::string{local} : std::string{"ja"};
        case team_shape::club:
            return local.empty() ? std::string{"*"} : std::string{local};
        case team_shape::joke:
            if (!local.empty() && core::bernoulli(r, _model.local_rate[region]) &&
                std::ranges::any_of(_model.templates[static_cast<std::size_t>(s)].items,
                                    [&](const auto& t) { return t.language == local; }))
            {
                return std::string{local};
            }
            return "en";
        default: return "en";
        }
    }

    bool has_club_forms_(std::string_view lang) const
    {
        return std::ranges::any_of(_model.templates[static_cast<std::size_t>(team_shape::club)].items,
                                   [&](const auto& t) { return t.language == lang; });
    }

    // The language of a country's club words: its club language when that has
    // club forms of its own, else "*", the generic forms ("FC {place}").
    std::string club_words_(std::string_view code) const
    {
        const auto it = _model.countries.find(code);
        if (it == _model.countries.end() || it->second.club_language.empty()) return "*";
        return has_club_forms_(it->second.club_language) ? it->second.club_language : std::string{"*"};
    }

    // A country for a club's place: the team's, else one of the region's by its
    // players, whose club words are in the language the team's names are in.
    std::string club_country_(const context& ctx, std::size_t region, std::string_view words, core::rng& r) const
    {
        if (ctx.has_country) return _model.places.contains(ctx.country) ? ctx.country : std::string{};
        const auto& pool = _model.club_countries[region];
        if (pool.empty()) return {};
        core::weighted_table<std::size_t> choice;
        core::weighted_table<std::size_t> any;
        for (std::size_t i = 0; i < pool.size(); ++i)
        {
            const auto players = _model.countries.find(pool[i])->second.players;
            any.add(i, players);
            choice.add(i, club_words_(pool[i]) == words ? players : 0.0);
        }
        return pool[choice.total_weight() > 0.0 ? choice.pick(r) : any.pick(r)];
    }

    std::optional<draft> draw_name_(team_shape s, const context& ctx, std::string_view local, std::size_t region,
                                    core::rng& r) const
    {
        namespace d = esportsteamgen_detail;
        const auto si = static_cast<std::size_t>(s);
        auto lang = shape_language_(s, ctx, local, region, r);
        auto spoken = lang == "*" ? std::string{"en"} : lang;
        const auto& list = _model.templates[si];
        std::string place;
        if (s == team_shape::club)
        {
            // The club words are the town's country's ("FK Kazan", "FC Tallinn"),
            // or the forced language's. A language without club forms of its own
            // takes the generic ones ("FC {place}"), in English unless forced.
            if (!has_club_forms_(lang)) lang = "*";
            const auto code = club_country_(ctx, region, lang, r);
            if (code.empty()) return std::nullopt;
            place = _model.places.find(code)->second.pick(r);
            if (!ctx.language) lang = club_words_(code);
            spoken = ctx.language ? *ctx.language : (lang == "*" ? std::string{"en"} : lang);
        }
        const auto accepts = [&](const d::name_template& t)
        {
            if (t.scope != "*" && t.scope != d::region_names[region]) return false;
            if (s == team_shape::club && lang == "*") return t.language == "*" || t.language == "en";
            return t.language == lang;
        };
        const auto pick = list.weights.try_pick_index(
            r, [&](std::size_t i, double w) { return accepts(list.items[i]) ? w : 0.0; });
        if (!pick) return std::nullopt;
        const auto& tmpl = list.items[*pick];
        const auto words_lang = tmpl.language == "*" ? std::string{"en"} : tmpl.language;
        std::string symbol;
        auto text = fill_(tmpl.parts, words_lang, region, place, r, &symbol);
        if (!text) return std::nullopt;
        draft out;
        // A joke name has no emblem, so no symbol, though a CS word in it has one.
        if (s != team_shape::joke) out.symbol = std::move(symbol);
        out.letters = s == team_shape::acronym || letters_only_(tmpl.parts);
        out.language = (tmpl.language == "*" || (s == team_shape::club && lang == "*")) ? spoken : words_lang;
        if (s == team_shape::acronym)
        {
            out.full_name = *text;
            // Every word's initial, "Gaming" included: "Iron Wolves Gaming" -> IWG.
            bool start = true;
            for (const char c : *text)
            {
                if (c == ' ' || c == '-')
                {
                    start = true;
                    continue;
                }
                if (start) out.short_name += d::fold_tag(std::string_view{&c, 1});
                start = false;
            }
            out.full_from_template = true;
        }
        else
        {
            out.short_name = std::move(*text);
            if (!tmpl.full.empty())
            {
                auto full = fill_(tmpl.full, words_lang, region, place, r);
                if (!full) return std::nullopt;
                out.full_name = std::move(*full);
                out.full_from_template = true;
            }
        }
        return out;
    }

    // A template of letter and digit slots alone ("{L}{d}", "{n}"), with no
    // word and no literal text but letters and digits.
    static bool letters_only_(const std::vector<esportsteamgen_detail::part>& parts)
    {
        if (parts.empty()) return false;
        return std::ranges::all_of(parts, [](const esportsteamgen_detail::part& p)
        {
            if (p.slot) return p.text == "L" || p.text == "l" || p.text == "d" || p.text == "n";
            return std::ranges::all_of(p.text, [](char c)
                                       { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); });
        });
    }

    static std::string apply_casing_(std::string_view name, team_shape shape, std::size_t casing, core::rng& r)
    {
        namespace d = esportsteamgen_detail;
        auto cps = d::code_points(name);
        switch (casing)
        {
        case 1:
            for (auto& c : cps) c = d::to_upper(c);
            break;
        case 2:
            for (auto& c : cps) c = d::to_lower(c);
            break;
        case 3:
        {
            if (std::ranges::count(cps, U' ') > 0 && shape != team_shape::compound)
            {
                // "The MongolZ": the last letter
                const auto last = std::ranges::find_if(cps.rbegin(), cps.rend(), d::is_letter);
                if (last != cps.rend()) *last = d::to_upper(*last);
                break;
            }
            if (std::ranges::count(cps, U' ') > 0)
            {
                // "Eternal Fire" -> "EternalFire"
                std::vector<char32_t> out;
                bool start = true;
                for (const auto c : cps)
                {
                    if (c == U' ')
                    {
                        start = true;
                        continue;
                    }
                    out.push_back(start ? d::to_upper(c) : c);
                    start = false;
                }
                cps = std::move(out);
                break;
            }
            std::vector<std::size_t> letters;
            for (std::size_t i = 0; i < cps.size(); ++i)
            {
                if (d::is_letter(cps[i])) letters.push_back(i);
            }
            if (letters.size() < 4) break;
            for (auto& c : cps) c = d::to_lower(c);
            const auto variant = core::bounded(r, 3);
            if (variant == 0)
            {
                // "paiN": the last letter
                cps[letters.back()] = d::to_upper(cps[letters.back()]);
            }
            else if (variant == 1)
            {
                // "FaZe": the first and an inner letter
                cps[letters.front()] = d::to_upper(cps[letters.front()]);
                const auto inner = 2 + core::bounded(r, letters.size() - 3);
                cps[letters[inner]] = d::to_upper(cps[letters[inner]]);
            }
            else
            {
                // "inSane": an inner letter only
                const auto inner = 1 + core::bounded(r, letters.size() - 2);
                cps[letters[inner]] = d::to_upper(cps[letters[inner]]);
            }
            break;
        }
        default: break;
        }
        return d::to_text(cps);
    }

    std::size_t draw_casing_(team_shape s, team_tier t, core::rng& r) const
    {
        const auto& w = _model.casing[static_cast<std::size_t>(s)][static_cast<std::size_t>(t)];
        return w.total_weight() > 0.0 ? w.pick(r) : 0;
    }

    // A tag for a name by the drawn rule, or nothing when none applies.
    std::optional<std::string> draw_tag_(std::string_view name, team_shape s, std::optional<std::uint8_t> forced,
                                         core::rng& r, const refuse_set& taken,
                                         const std::unordered_set<std::string>* league_tags) const
    {
        namespace d = esportsteamgen_detail;
        const auto src = d::read_tag_source(name);
        if (src.letters.empty()) return std::nullopt;
        for (std::size_t k = 0; k < d::tag_attempts; ++k)
        {
            const std::size_t n = forced ? *forced : _model.tag_lengths.pick(r);
            const auto c = d::tag_candidates(src, n, forced.has_value());
            std::string tag;
            const bool short_name = src.letters.size() <= 4 || s == team_shape::acronym || s == team_shape::alphanumeric;
            if (short_name && !c[2].empty() && k == 0)
            {
                tag = c[2]; // the name itself
            }
            else
            {
                core::weighted_table<std::size_t> rules;
                for (std::size_t i = 0; i < 5; ++i) rules.add(i, c[i].empty() ? 0.0 : _model.tag_rule_weight[i]);
                if (!(rules.total_weight() > 0.0))
                {
                    if (forced) return std::nullopt;
                    continue;
                }
                tag = c[rules.pick(r)];
            }
            const auto folded = d::fold_tag(tag);
            if (tag_refused_(folded) || taken.refuses_tag(folded)) continue;
            if (league_tags != nullptr && league_tags->contains(folded)) continue;
            return tag;
        }
        return std::nullopt;
    }

    bool tag_refused_(const std::string& folded) const
    {
        return folded.empty() || _model.real.refuses_tag(folded) || _model.tag_block.contains(folded);
    }

    bool refused_(std::string_view name, const context& ctx) const
    {
        const auto f = esportsteamgen_detail::fold(name);
        return f.empty() || _model.real.refuses(f) || ctx.taken.refuses(f);
    }

    esports_team make_main_(const esports_team_request& request, const context& ctx, std::uint64_t call_seed) const
    {
        namespace d = esportsteamgen_detail;
        const core::rng call{call_seed};
        std::size_t region = 0;
        if (ctx.region)
        {
            region = *ctx.region;
        }
        else
        {
            auto rr = call.split("region");
            core::weighted_table<std::size_t> w;
            for (std::size_t i = 0; i < 3; ++i) w.add(i, _model.region_weight[i]);
            region = w.pick(rr);
        }
        std::string local = ctx.local_language;
        if (!ctx.has_country)
        {
            auto lr = call.split("local");
            core::weighted_table<std::size_t> w;
            for (std::size_t i = 0; i < 6; ++i) w.add(i, _model.local_share[region][i]);
            if (w.total_weight() > 0.0) local = d::local_languages[w.pick(lr)];
        }
        const auto tier = static_cast<std::size_t>(request.tier);

        for (std::size_t attempt = 0; attempt < d::max_attempts; ++attempt)
        {
            const core::rng base = attempt == 0 ? call : call.split(attempt);
            // The shape is drawn once and kept while its names are refused, so
            // refusals (common among plain words) do not move the shape shares;
            // the last attempts draw it again.
            auto rs = attempt < d::max_attempts - d::shape_redraws ? call.split("shape") : base.split("shape");
            team_shape shape{};
            if (request.shape)
            {
                shape = *request.shape;
            }
            else
            {
                const auto pick = _model.shapes[region][tier].try_pick_index(
                    rs, [&](std::size_t s, double w) { return shape_weight_(s, w, request, ctx, region); });
                if (!pick) throw std::invalid_argument("esports_team_request: every shape is left out");
                shape = static_cast<team_shape>(*pick);
            }
            auto rw = base.split("words");
            auto name = draw_name_(shape, ctx, local, region, rw);
            if (!name) continue;
            auto rc = base.split("casing");
            name->short_name = apply_casing_(name->short_name, shape, draw_casing_(shape, request.tier, rc), rc);
            if (d::length(name->short_name) > request.max_length) continue;
            if (refused_(name->short_name, ctx)) continue;

            auto rf = base.split("form");
            std::string full;
            if (name->full_from_template)
            {
                full = name->full_name;
            }
            else
            {
                const auto si = static_cast<std::size_t>(shape);
                const auto f = _model.form_weights.try_pick_index(
                    rf, [&](std::size_t i, double w) { return _model.forms[i].shapes[si] ? w : 0.0; });
                full = f ? _model.forms[*f].text : std::string{"{}"};
                full.replace(full.find("{}"), 2, name->short_name);
            }
            if (refused_(full, ctx)) continue;

            auto rt = base.split("tag");
            auto tag = draw_tag_(name->short_name, shape, request.tag_length, rt, ctx.taken, nullptr);
            if (!tag) continue;

            esports_team t;
            t._signature = {.seed = call_seed, .data = data_hash()};
            t.short_name = std::move(name->short_name);
            t.full_name = std::move(full);
            t.tag = std::move(*tag);
            t.shape = shape;
            t.region = static_cast<team_region>(region);
            t.language = std::move(name->language);
            t.tier = request.tier;
            t.division = team_division::main;
            if (!name->symbol.empty()) t.symbol = std::move(name->symbol);
            t.letters = name->letters;
            t.evidence = {.shape = request.shape ? "request" : _model.shape_evidence[region][static_cast<std::size_t>(shape)],
                          .words = "curated",
                          .full_name = name->full_from_template ? "curated" : "measured",
                          .tag = "curated"};
            return t;
        }
        throw std::runtime_error(std::format("estg: no team after {} attempts (region {}, tier {}{}{})", d::max_attempts,
                                             d::region_names[region], to_string(request.tier),
                                             request.shape ? ", shape " + std::string{to_string(*request.shape)} : "",
                                             ctx.language ? ", language " + *ctx.language : ""));
    }

    double shape_weight_(std::size_t s, double w, const esports_team_request& request, const context& ctx,
                         std::size_t region) const
    {
        const auto shape = static_cast<team_shape>(s);
        if (shape == team_shape::sponsor && !request.sponsors) return 0.0;
        if (shape == team_shape::club && !request.clubs) return 0.0;
        if (shape == team_shape::joke && request.jokes == false) return 0.0;
        if (ctx.language) return shape_speaks_(s, *ctx.language) ? w : 0.0;
        if (shape == team_shape::club && _model.club_countries[region].empty() && !ctx.has_country) return 0.0;
        if (shape == team_shape::club && ctx.has_country && !_model.places.contains(ctx.country)) return 0.0;
        if (shape == team_shape::local && ctx.has_country && ctx.local_language.empty())
        {
            // A country without a local language of 1.0 keeps only the
            // region's Japanese loanwords (decision 15).
            const auto ja = *esportsteamgen_detail::index_of(esportsteamgen_detail::local_languages, "ja");
            return w * _model.local_share[region][ja];
        }
        return w;
    }

    // A caller's parent, as a main team.
    esports_team given_parent_(const std::string& parent, const esports_team_request& request, const context& ctx,
                               std::uint64_t call_seed) const
    {
        const core::rng call{call_seed};
        std::size_t region = 0;
        if (ctx.region)
        {
            region = *ctx.region;
        }
        else
        {
            auto rr = call.split("region");
            core::weighted_table<std::size_t> w;
            for (std::size_t i = 0; i < 3; ++i) w.add(i, _model.region_weight[i]);
            region = w.pick(rr);
        }
        esports_team t;
        t.short_name = parent;
        t.full_name = parent;
        if (request.parent_tag)
        {
            t.tag = *request.parent_tag;
        }
        else
        {
            auto rt = call.split("parent_tag");
            auto tag = draw_tag_(parent, team_shape::word, request.tag_length, rt, ctx.taken, nullptr);
            t.tag = tag ? *tag : get_tag(parent, request.tag_length.value_or(3));
        }
        t.shape = team_shape::word;
        t.region = static_cast<team_region>(region);
        t.language = "en";
        t.tier = request.tier;
        t.evidence = {.shape = "request", .words = "request", .full_name = "request", .tag = "curated"};
        return t;
    }

    // A division's tag: the parent's, cut to leave room for the mark within 5
    // characters ("SHAM" + "fe" -> "SHAfe"). A former roster's "ex-" is not
    // counted.
    static std::string division_tag_(std::string_view parent, std::string_view mark)
    {
        const auto room = mark.size() < 5 ? 5 - mark.size() : std::size_t{1};
        return std::string{parent.substr(0, std::max<std::size_t>(room, 1))} + std::string{mark};
    }

    esports_team make_division_(const esports_team& main, team_division division, core::rng& r, const refuse_set& taken,
                                const std::unordered_set<std::string>* league_names, std::uint64_t seed) const
    {
        namespace d = esportsteamgen_detail;
        const auto di = static_cast<std::size_t>(division);
        const auto& suffixes = _model.divisions[di];
        if (suffixes.empty() || !(_model.division_weights[di].total_weight() > 0.0))
        {
            throw std::runtime_error("estg: no suffixes for division " + std::string{to_string(division)});
        }
        context ctx;
        ctx.taken = taken;
        for (std::size_t attempt = 0; attempt < d::max_attempts; ++attempt)
        {
            const auto& sfx = suffixes[_model.division_weights[di].pick(r)];
            esports_team t = main;
            t.division = division;
            t.parent = main.short_name;
            if (sfx.suffix == "{own}")
            {
                const auto own_kind = division == team_division::female ? "female_own" : "academy_own";
                const auto* w = draw_word_("en", own_kind, static_cast<std::size_t>(main.region), r);
                if (w == nullptr) w = draw_word_("en", "creature", static_cast<std::size_t>(main.region), r);
                if (w == nullptr) continue;
                t.short_name = w->text;
                t.full_name = w->text;
                t.tag = division_tag_(main.tag, sfx.tag_mark);
                t.shape = team_shape::word;
                t.language = "en";
            }
            else if (sfx.suffix == "ex-")
            {
                t.short_name = "ex-" + main.short_name;
                t.full_name = "ex-" + main.full_name;
                t.tag = "ex-" + main.tag;
            }
            else
            {
                t.short_name = main.short_name + " " + sfx.suffix;
                t.full_name = main.full_name + " " + sfx.suffix;
                t.tag = division_tag_(main.tag, sfx.tag_mark);
            }
            if (refused_(t.short_name, ctx)) continue;
            const auto folded_tag = d::fold_tag(t.tag);
            if (tag_refused_(folded_tag) || taken.refuses_tag(folded_tag)) continue;
            if (league_names != nullptr && (league_names->contains(d::fold(t.short_name)) ||
                                            league_names->contains("#" + folded_tag)))
            {
                continue;
            }
            t._signature = {.seed = seed, .data = data_hash()};
            return t;
        }
        throw std::runtime_error("estg: no " + std::string{to_string(division)} + " division of '" + main.short_name +
                                 "' after the attempts");
    }

    // -- Helpers ----------------------------------------------------------

    struct auto_probe_tag {};

    explicit estg(auto_probe_tag /*tag*/)
    {
        if (!load(dataset::lite)) (void)load(dataset::full);
    }

    static std::span<const core::embedded_file> embedded_files_()
    {
#ifdef DASMIG_ESPORTS_TEAM_NAME_EMBED
        return embedded::esportsteamgen::files;
#else
        return {};
#endif
    }

    std::uint64_t draw_seed_() { return _engine(); }

    void require_data_() const
    {
        if (!_model.loaded) throw std::runtime_error("No esports team data loaded. Call load() first.");
    }

    tables _tables{make_tables_()};
    model _model;
    core::rng _engine{core::rng::from_entropy()};
};

inline std::string estg::get_tag(std::string_view name, std::uint8_t length) const
{
    namespace d = esportsteamgen_detail;
    if (length < 2 || length > 5) throw std::invalid_argument("get_tag: length must be 2 to 5");
    const auto src = d::read_tag_source(name);
    if (src.letters.empty()) throw std::invalid_argument("get_tag: the name has no letters or digits");
    const auto c = d::tag_candidates(src, length, true);
    std::vector<std::string> order;
    for (const auto i : {2, 1, 3, 0})
    {
        if (!c.at(static_cast<std::size_t>(i)).empty()) order.push_back(c.at(static_cast<std::size_t>(i)));
    }
    for (const auto& t : order)
    {
        if (!tag_refused_(d::fold_tag(t))) return t;
    }
    if (auto t = d::first_accepted_subsequence(src.letters, length,
                                               [&](const std::string& tag) { return !tag_refused_(d::fold_tag(tag)); });
        !t.empty())
    {
        return t;
    }
    for (const auto& t : order)
    {
        if (!_model.tag_block.contains(d::fold_tag(t))) return t;
    }
    if (auto t = d::first_accepted_subsequence(
            src.letters, length, [&](const std::string& tag) { return !_model.tag_block.contains(d::fold_tag(tag)); });
        !t.empty())
    {
        return t;
    }
    return src.letters.substr(0, length);
}

inline std::vector<esports_team> estg::get_league(const league_request& request, std::uint64_t call_seed) const
{
    namespace d = esportsteamgen_detail;
    require_data_();
    if (request.team.division != team_division::main || request.team.parent)
    {
        throw std::invalid_argument("league_request: the team request must be for main teams");
    }
    if (!(request.academies >= 0.0 && request.academies <= 1.0))
    {
        throw std::invalid_argument("league_request: academies must be 0 to 1");
    }
    const auto check_shares = [](std::span<const double> shares, std::string_view what)
    {
        double total = 0.0;
        for (const auto s : shares)
        {
            if (!std::isfinite(s) || s < 0.0) throw std::invalid_argument(std::string{what} + " must be non-negative");
            total += s;
        }
        if (!(total > 0.0)) throw std::invalid_argument(std::string{what} + " must have a positive total");
    };
    if (request.region_shares) check_shares(*request.region_shares, "league_request: region_shares");
    if (request.tier_shares) check_shares(*request.tier_shares, "league_request: tier_shares");
    const auto ctx = resolve_(request.team); // validates the team request
    if (request.count == 0) return {};

    // Tiers as counts by the largest remainder, in ranking order.
    const auto shares = request.tier_shares.value_or(d::ranking_tier_shares);
    const double total = shares[0] + shares[1] + shares[2] + shares[3];
    std::array<std::size_t, 4> counts{};
    std::array<double, 4> rest{};
    std::size_t assigned = 0;
    for (std::size_t t = 0; t < 4; ++t)
    {
        const double exact = static_cast<double>(request.count) * shares[t] / total;
        counts[t] = static_cast<std::size_t>(std::floor(exact));
        rest[t] = exact - static_cast<double>(counts[t]);
        assigned += counts[t];
    }
    while (assigned < request.count)
    {
        std::size_t best = 0;
        for (std::size_t t = 1; t < 4; ++t)
        {
            if (rest[t] > rest[best]) best = t;
        }
        ++counts[best];
        rest[best] = -1.0;
        ++assigned;
    }
    std::vector<team_tier> tiers;
    for (std::size_t t = 0; t < 4; ++t) tiers.insert(tiers.end(), counts[t], static_cast<team_tier>(t));

    const core::rng call{call_seed};
    auto rr = call.split("regions");
    core::weighted_table<std::size_t> region_w;
    const auto rs = request.region_shares.value_or(_model.region_weight);
    for (std::size_t i = 0; i < 3; ++i) region_w.add(i, rs[i]);

    std::unordered_set<std::string> names; // folded short and full names; "#" + folded tags
    std::vector<esports_team> out;
    out.reserve(request.count);
    const std::size_t league_attempts = 64;
    for (std::size_t i = 0; i < request.count; ++i)
    {
        auto r = request.team;
        r.tier = tiers[i];
        const auto drawn_region = static_cast<team_region>(region_w.pick(rr));
        if (!ctx.region) r.region = drawn_region;
        bool done = false;
        for (std::size_t k = 0; k < league_attempts && !done; ++k)
        {
            const auto seed = core::attempt_seed(call_seed, i, k);
            esports_team t;
            try
            {
                t = get_team(r, seed);
            }
            catch (const std::runtime_error&)
            {
                continue;
            }
            const auto fs = d::fold(t.short_name);
            const auto ff = d::fold(t.full_name);
            const auto ft = "#" + d::fold_tag(t.tag);
            if (names.contains(fs) || names.contains(ff) || names.contains(ft)) continue;
            names.insert(fs);
            names.insert(ff);
            names.insert(ft);
            out.push_back(std::move(t));
            done = true;
        }
        if (!done)
        {
            throw std::invalid_argument(std::format("get_league: only {} unique teams could be drawn of the {} asked",
                                                    i, request.count));
        }
    }

    const auto academies = static_cast<std::size_t>(std::llround(request.academies * static_cast<double>(request.count)));
    if (academies > 0)
    {
        auto ra = call.split("academies");
        const auto parents = core::sample_indices(ra, request.count, academies);
        for (std::size_t k = 0; k < parents.size(); ++k)
        {
            const auto main = out[parents[k]];
            const auto seed = core::item_seed(call_seed, request.count + k);
            auto r = core::rng{seed}.split("division");
            auto a = make_division_(main, team_division::academy, r, ctx.taken, &names, seed);
            a.tier = static_cast<team_tier>(std::min<std::size_t>(static_cast<std::size_t>(main.tier) + 1, 3));
            names.insert(d::fold(a.short_name));
            names.insert(d::fold(a.full_name));
            names.insert("#" + d::fold_tag(a.tag));
            out.push_back(std::move(a));
        }
    }
    return out;
}

} // namespace dasmig

#endif // DASMIG_ESPORTSTEAMGEN_HPP
