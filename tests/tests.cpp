#include "catch_amalgamated.hpp"
#include "../dasmig/esportsteamgen.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <format>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using dasmig::esports_team_request;
using dasmig::team_division;
using dasmig::team_region;
using dasmig::team_shape;
using dasmig::team_tier;

// Known answers (rule 2), recorded on clang 22 and checked on gcc and MSVC.
#define KAT_DATA_HASH 0x1a03b0585f500096ULL
#define KAT_1 R"({"short_name":"Kodira","full_name":"Kodira Esports","tag":"KD","shape":"coined","region":"europe","language":"en","tier":"challenger","division":"main","parent":null,"symbol":null,"letters":false,"evidence":{"shape":"measured","words":"curated","full_name":"measured","tag":"curated"},"signature":{"seed":"0000000000000001","data":"1a03b0585f500096"}})"
#define KAT_3 R"({"short_name":"COMANDO","full_name":"COMANDO","tag":"COM","shape":"local","region":"americas","language":"pt","tier":"elite","division":"main","parent":null,"symbol":null,"letters":false,"evidence":{"shape":"measured","words":"curated","full_name":"measured","tag":"curated"},"signature":{"seed":"0000000000000003","data":"1a03b0585f500096"}})"
#define KAT_5 R"({"short_name":"Seedlings","full_name":"Seedlings","tag":"TERA","shape":"word","region":"europe","language":"en","tier":"challenger","division":"academy","parent":"TERION","symbol":null,"letters":false,"evidence":{"shape":"measured","words":"curated","full_name":"measured","tag":"curated"},"signature":{"seed":"0000000000000005","data":"1a03b0585f500096"}})"
#define KAT_10000 0x1a61bcb32fe52dfaULL
#define KAT_LEAGUE 0xdfcbbdc5fc343d28ULL
#define KAT_BATCH 0xfaa0b93932948c36ULL

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static dasmig::estg make_loaded_generator()
{
    dasmig::estg gen;
    if (!gen.load(dasmig::dataset::lite))
    {
        for (const auto* candidate : {"resources/lite", "../resources/lite"})
        {
            if (std::filesystem::is_directory(candidate))
            {
                gen.load(std::filesystem::path{candidate});
                break;
            }
        }
    }
    REQUIRE(gen.has_data());
    return gen;
}

static const dasmig::estg& shared_generator()
{
    static const dasmig::estg gen = make_loaded_generator();
    return gen;
}

static std::size_t code_points(const std::string& s)
{
    return dasmig::esportsteamgen_detail::length(s);
}

// ---------------------------------------------------------------------------
// Loading
// ---------------------------------------------------------------------------

TEST_CASE("load(dataset::lite) loads every table", "[loading]")
{
    const auto& gen = shared_generator();
    for (const auto t : {dasmig::esports_team_table::shapes, dasmig::esports_team_table::words,
                         dasmig::esports_team_table::templates, dasmig::esports_team_table::real})
    {
        REQUIRE(gen.layers(t).size() == 1);
    }
    REQUIRE(gen.data_hash() != 0);
}

TEST_CASE("load - non-existent path is a no-op", "[loading]")
{
    dasmig::estg gen;
    gen.load(std::filesystem::path{"no/such/directory"});
    REQUIRE_FALSE(gen.has_data());
    REQUIRE(gen.data_hash() == 0);
}

#ifndef DASMIG_ESPORTS_TEAM_NAME_EMBED // compiled-in data is never missing
TEST_CASE("load(dataset) returns false for a missing tier", "[loading]")
{
    const auto old_cwd = std::filesystem::current_path();
    const auto tmp = std::filesystem::temp_directory_path() / "estg_empty_dir";
    std::filesystem::create_directories(tmp);
    std::filesystem::current_path(tmp);
    dasmig::estg gen;
    const bool loaded = gen.load(dasmig::dataset::full);
    std::filesystem::current_path(old_cwd);
    std::filesystem::remove_all(tmp);
    REQUIRE_FALSE(loaded);
    REQUIRE_FALSE(gen.has_data());
}
#endif

TEST_CASE("the singleton loads data on first use", "[loading]")
{
    REQUIRE(dasmig::estg::instance().has_data());
}

// ---------------------------------------------------------------------------
// Generation
// ---------------------------------------------------------------------------

TEST_CASE("get_team throws when no data is loaded", "[generation]")
{
    dasmig::estg gen;
    REQUIRE_THROWS_AS(gen.get_team(), std::runtime_error);
    REQUIRE_THROWS_AS(gen.get_team(esports_team_request{}, std::uint64_t{1}), std::runtime_error);
    REQUIRE_THROWS_AS(gen.get_league({}, 1), std::runtime_error);
}

TEST_CASE("get_team with a seed is deterministic and replays", "[generation][seed]")
{
    auto gen = make_loaded_generator();
    for (std::uint64_t s = 0; s < 200; ++s)
    {
        REQUIRE(gen.get_team({}, s).to_json() == gen.get_team({}, s).to_json());
    }
    const auto v = gen.get_team();
    REQUIRE(gen.get_team({}, v.seed()).to_json() == v.to_json());
    const auto other = make_loaded_generator();
    REQUIRE(other.get_team({}, 42).to_json() == gen.get_team({}, 42).to_json());
}

TEST_CASE("a team's parts are filled and fit the request", "[generation]")
{
    const auto& gen = shared_generator();
    for (std::uint64_t s = 0; s < 2000; ++s)
    {
        const auto t = gen.get_team({}, s);
        REQUIRE_FALSE(t.short_name.empty());
        REQUIRE_FALSE(t.full_name.empty());
        REQUIRE(t.tag.size() >= 2);
        REQUIRE(t.tag.size() <= 5);
        REQUIRE(code_points(t.short_name) <= 20);
        REQUIRE(t.tier == team_tier::challenger);
        REQUIRE(t.division == team_division::main);
        REQUIRE_FALSE(t.parent);
        REQUIRE_FALSE(t.language.empty());
        REQUIRE(t.evidence.words == "curated");
        REQUIRE(t.evidence.tag == "curated");
        REQUIRE(dasmig::core::is_utf8(t.short_name));
        REQUIRE(dasmig::core::is_utf8(t.full_name));
    }
}

TEST_CASE("every shape can be forced", "[generation][shape]")
{
    const auto& gen = shared_generator();
    for (std::size_t i = 0; i < 13; ++i)
    {
        const auto shape = static_cast<team_shape>(i);
        esports_team_request r;
        r.shape = shape;
        for (std::uint64_t s = 0; s < 50; ++s)
        {
            const auto t = gen.get_team(r, s);
            REQUIRE(t.shape == shape);
            REQUIRE(t.evidence.shape == "request");
        }
    }
    esports_team_request latin;
    latin.shape = team_shape::latin;
    REQUIRE(gen.get_team(latin, 1).language == "la");
    esports_team_request acronym;
    acronym.shape = team_shape::acronym;
    for (std::uint64_t s = 0; s < 100; ++s)
    {
        const auto t = gen.get_team(acronym, s);
        // The short name is the initials of the full name, its expansion.
        std::string initials;
        bool start = true;
        for (const char c : t.full_name)
        {
            if (c == ' ' || c == '-')
            {
                start = true;
                continue;
            }
            if (start) initials += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            start = false;
        }
        REQUIRE(t.short_name == initials);
    }
}

TEST_CASE("drawn shapes follow the tier", "[generation][stats]")
{
    const auto& gen = shared_generator();
    auto share = [&](team_tier tier, team_shape shape)
    {
        esports_team_request r;
        r.tier = tier;
        int n = 0;
        for (std::uint64_t s = 0; s < 4000; ++s) n += gen.get_team(r, s).shape == shape ? 1 : 0;
        return n / 4000.0;
    };
    // Jokes rise from 3% of the elite to 30% of amateurs (design section 5.2).
    REQUIRE(share(team_tier::elite, team_shape::joke) < 0.06);
    REQUIRE(share(team_tier::amateur, team_shape::joke) > 0.2);
}

TEST_CASE("shapes can be left out", "[generation][shape]")
{
    const auto& gen = shared_generator();
    esports_team_request r;
    r.sponsors = false;
    r.clubs = false;
    r.jokes = false;
    r.tier = team_tier::amateur;
    for (std::uint64_t s = 0; s < 2000; ++s)
    {
        const auto shape = gen.get_team(r, s).shape;
        REQUIRE(shape != team_shape::sponsor);
        REQUIRE(shape != team_shape::club);
        REQUIRE(shape != team_shape::joke);
    }
}

TEST_CASE("country and region", "[generation][country]")
{
    const auto& gen = shared_generator();
    const std::map<std::string, team_region> expected{
        {"BR", team_region::americas}, {"us", team_region::americas}, {"DE", team_region::europe},
        {"TR", team_region::europe},   {"MA", team_region::europe},   {"CN", team_region::asia},
        {"AU", team_region::asia},     {"ZA", team_region::asia},     {"NG", team_region::asia}};
    for (const auto& [code, region] : expected)
    {
        esports_team_request r;
        r.country = code;
        for (std::uint64_t s = 0; s < 20; ++s) REQUIRE(gen.get_team(r, s).region == region);
    }
    esports_team_request given;
    given.country = "ZA";
    given.region = team_region::europe; // the region wins
    REQUIRE(gen.get_team(given, 3).region == team_region::europe);

    // A Brazilian team's local words are Portuguese.
    esports_team_request br;
    br.country = "BR";
    br.shape = team_shape::local;
    for (std::uint64_t s = 0; s < 30; ++s) REQUIRE(gen.get_team(br, s).language == "pt");
    br.shape = team_shape::club;
    for (std::uint64_t s = 0; s < 30; ++s) REQUIRE(gen.get_team(br, s).language == "pt");
}

TEST_CASE("club words are the town's country's, and its towns those of countries that play",
          "[generation][club]")
{
    const auto& gen = shared_generator();
    esports_team_request r;
    r.shape = team_shape::club;
    // Estonia's teams speak Russian, but its clubs' words are not Russian.
    r.country = "EE";
    for (std::uint64_t s = 0; s < 40; ++s)
    {
        const auto t = gen.get_team(r, s);
        INFO(t.full_name);
        REQUIRE(t.language == "en");
        REQUIRE(t.full_name.find("Klub") == std::string::npos);
    }
    r.country = "RU";
    for (std::uint64_t s = 0; s < 40; ++s) REQUIRE(gen.get_team(r, s).language == "ru");

    // A town of a country with no players in Valve's sample is never drawn.
    auto layered = make_loaded_generator();
    layered.extend_from_string(dasmig::esports_team_table::places,
                               "country\tplace\tweight\nGW\tZzbissau\t100000000\nAU\tZzsydney\t100000000\n",
                               "towns.tsv");
    esports_team_request asia;
    asia.shape = team_shape::club;
    asia.region = team_region::asia;
    int sydney = 0;
    for (std::uint64_t s = 0; s < 300; ++s)
    {
        const auto t = layered.get_team(asia, s);
        REQUIRE(t.full_name.find("Zzbissau") == std::string::npos);
        if (t.full_name.find("Zzsydney") != std::string::npos) ++sydney;
    }
    REQUIRE(sydney > 0);
}

TEST_CASE("a region draws no language it has no names in", "[generation][language]")
{
    const auto& gen = shared_generator();
    esports_team_request r;
    r.region = team_region::asia;
    for (std::uint64_t s = 0; s < 3000; ++s)
    {
        const auto lang = gen.get_team(r, s).language;
        REQUIRE(lang != "pl");
        REQUIRE(lang != "pt");
        REQUIRE(lang != "es");
    }
}

TEST_CASE("a forced language", "[generation][language]")
{
    const auto& gen = shared_generator();
    for (const auto* lang : {"en", "la", "pt", "es", "ja", "ru", "pl", "zh"})
    {
        esports_team_request r;
        r.language = lang;
        for (std::uint64_t s = 0; s < 40; ++s) REQUIRE(gen.get_team(r, s).language == lang);
    }
    esports_team_request la;
    la.language = "LA"; // any case
    REQUIRE(gen.get_team(la, 1).shape == team_shape::latin);
}

TEST_CASE("max_length and tag_length are respected", "[generation]")
{
    const auto& gen = shared_generator();
    esports_team_request r;
    r.max_length = 8;
    r.tier = team_tier::amateur;
    for (std::uint64_t s = 0; s < 20000; ++s) REQUIRE(code_points(gen.get_team(r, s).short_name) <= 8);
    for (std::uint8_t n = 2; n <= 5; ++n)
    {
        esports_team_request t;
        t.tag_length = n;
        for (std::uint64_t s = 0; s < 3000; ++s) REQUIRE(gen.get_team(t, s).tag.size() == n);
    }
}

TEST_CASE("no tag spells a blocked word", "[generation][tag]")
{
    const auto& gen = shared_generator();
    const std::set<std::string> blocked{"ASS", "FAG", "NIG", "KKK", "SS", "SEX", "CUM", "TIT", "NAZI", "FU"};
    for (std::uint64_t s = 0; s < 20000; ++s)
    {
        REQUIRE_FALSE(blocked.contains(gen.get_team({}, s).tag));
    }
    REQUIRE(gen.get_tag("Assassins", 3) != "ASS");
}

// ---------------------------------------------------------------------------
// Real names (design section 6)
// ---------------------------------------------------------------------------

TEST_CASE("fold gives the same as the data build", "[real]")
{
    // scripts/check_team.py holds the same pairs.
    using dasmig::esportsteamgen_detail::fold;
    const std::map<std::string, std::string> folds{
        {"FaZe", "faze"},           {"FAZE", "faze"},       {"FaZe Clan", "faze"},
        {"SemperFiZ", "semperfis"}, {"Team Liquid", "liquid"}, {"1win", "iwin"},
        {"1WIN", "iwin"},           {"The MongolZ", "themongols"}, {"Natus Vincere", "natusvincere"},
        {"G2 Esports", "g2"},       {"9z Team", "9s"},      {"KRÜ", "kru"},
        {"Grêmio", "gremio"},       {"Famalicão", "famalicao"}, {"Virtus.pro", "virtuspro"},
        {"Team", "team"},           {"e-Sports", "esports"}, {"100 Thieves", "ioothieves"},
        {"Łódź", "lods"}};
    for (const auto& [name, folded] : folds)
    {
        INFO(name);
        REQUIRE(fold(name) == folded);
    }
}

TEST_CASE("real teams are refused in any spelling", "[real]")
{
    const auto& gen = shared_generator();
    for (const auto* name : {"Natus Vincere", "NAVI", "FaZe Clan", "faze", "Team Liquid", "G2 Esports", "Astralis",
                             "Team Vitality", "MOUZ", "mousesports", "HEROIC", "Team Spirit", "FURIA", "Ninjas in Pyjamas",
                             "The MongolZ", "Eternal Fire", "Cloud9", "Complexity", "Fnatic", "ENCE", "BIG", "MIBR",
                             "paiN", "Imperial", "9z", "Virtus.pro", "1win", "BetBoom", "100 Thieves", "TYLOO",
                             "Rare Atom", "Lynn Vision", "GamerLegion", "FlyQuest", "Monte", "Falcons", "Aurora",
                             "Betway", "Parimatch", "Red Bull", "Logitech", "SK Gaming", "iBUYPOWER", "Titan",
                             "Team Dignitas", "Copenhagen Flames", "Flipsid3 Tactics", "Gambit Esports",
                             // Clubs the club templates make, and bookmakers.
                             "FC Haskovo", "Melbourne Football Club", "Manaus Futebol Clube", "Winbet", "7bet",
                             "Megabet"})
    {
        INFO(name);
        REQUIRE(gen.is_real(name));
    }
    // One edit from a real name, from six letters.
    REQUIRE(gen.is_real("Astraliss"));
    REQUIRE(gen.is_real("Vitalty"));
    REQUIRE(gen.is_real("FURIA Esports"));
    REQUIRE_FALSE(gen.is_real(""));
    REQUIRE_FALSE(gen.is_real("Kestrel Quantum"));
}

TEST_CASE("no drawn name is real", "[real]")
{
    const auto& gen = shared_generator();
    for (std::uint64_t s = 0; s < 20000; ++s)
    {
        esports_team_request r;
        r.tier = static_cast<team_tier>(s % 4);
        const auto t = gen.get_team(r, s);
        INFO(t.short_name);
        REQUIRE_FALSE(gen.is_real(t.short_name));
        REQUIRE_FALSE(gen.is_real(t.full_name));
    }
}

TEST_CASE("taken names and tags are refused", "[real][taken]")
{
    const auto& gen = shared_generator();
    for (std::uint64_t s = 0; s < 200; ++s)
    {
        const auto first = gen.get_team({}, s);
        esports_team_request r;
        r.taken = {first.short_name, first.tag};
        const auto second = gen.get_team(r, s);
        REQUIRE(dasmig::esportsteamgen_detail::fold(second.short_name) !=
                dasmig::esportsteamgen_detail::fold(first.short_name));
        REQUIRE(dasmig::esportsteamgen_detail::fold_tag(second.tag) !=
                dasmig::esportsteamgen_detail::fold_tag(first.tag));
    }
}

// ---------------------------------------------------------------------------
// Tags (design section 5.4)
// ---------------------------------------------------------------------------

TEST_CASE("get_tag applies the rules", "[tag]")
{
    const auto& gen = shared_generator();
    REQUIRE(gen.get_tag("Kestrel", 3) == "KST");
    REQUIRE(gen.get_tag("Iron Wolves", 2) == "IW");
    REQUIRE(gen.get_tag("Iron Wolves Gaming", 2) == "IW"); // suffix words left out
    REQUIRE(gen.get_tag("QX7", 3) == "QX7");
    REQUIRE(gen.get_tag("KrakenQuest", 2) == "KQ");
    REQUIRE(gen.get_tag("The Nomads", 3) == "NMD");
    REQUIRE(gen.get_tag("Grêmio Velho", 2) == "GV");
    REQUIRE(gen.get_tag("Zo", 4) == "ZO"); // shorter when the name is
    REQUIRE_THROWS_AS(gen.get_tag("Kestrel", 1), std::invalid_argument);
    REQUIRE_THROWS_AS(gen.get_tag("Kestrel", 6), std::invalid_argument);
    REQUIRE_THROWS_AS(gen.get_tag("!!", 3), std::invalid_argument);
}

// ---------------------------------------------------------------------------
// Divisions (design section 5.6)
// ---------------------------------------------------------------------------

TEST_CASE("divisions of a drawn team", "[division]")
{
    const auto& gen = shared_generator();
    bool cut = false;
    for (std::uint64_t s = 0; s < 300; ++s)
    {
        const auto main = gen.get_team({}, s);
        for (const auto d : {team_division::academy, team_division::female, team_division::former})
        {
            esports_team_request r;
            r.division = d;
            const auto t = gen.get_team(r, s);
            REQUIRE(t.division == d);
            REQUIRE(t.parent == main.short_name); // the main team of the same seed
            REQUIRE_FALSE(gen.is_real(t.short_name));
            if (d == team_division::former)
            {
                REQUIRE(t.short_name == "ex-" + main.short_name);
                REQUIRE(t.tag == "ex-" + main.tag);
            }
            else
            {
                // The parent's tag, cut to leave room for the mark within 5.
                INFO(main.tag << " -> " << t.tag);
                REQUIRE(t.tag.size() <= 5);
                const auto keep = std::min(main.tag.size(), std::size_t{2});
                REQUIRE(t.tag.starts_with(main.tag.substr(0, keep)));
                REQUIRE(t.tag.size() > keep);
                if (main.tag.size() == 4 && t.tag.ends_with("fe"))
                {
                    REQUIRE(t.tag == main.tag.substr(0, 3) + "fe"); // "SHAM" -> "SHAfe"
                    cut = true;
                }
            }
        }
    }
    REQUIRE(cut);
}

TEST_CASE("divisions of a given parent", "[division]")
{
    const auto& gen = shared_generator();
    esports_team_request r;
    r.parent = "Kestrel";
    r.division = team_division::former;
    const auto ex = gen.get_team(r, 1);
    REQUIRE(ex.short_name == "ex-Kestrel");
    REQUIRE(ex.parent == "Kestrel");
    r.division = team_division::academy;
    for (std::uint64_t s = 0; s < 50; ++s)
    {
        const auto a = gen.get_team(r, s);
        REQUIRE(a.parent == "Kestrel");
        REQUIRE(a.tag.size() >= 3);
    }
    r.parent = "Natus Vincere";
    REQUIRE_THROWS_AS(gen.get_team(r, 1), std::invalid_argument); // a real parent
}

TEST_CASE("a division builds on the parent's tag it is given", "[division]")
{
    const auto& gen = shared_generator();
    esports_team_request r;
    r.parent = "Kestrel";
    r.division = team_division::former;
    r.parent_tag = "KSL";
    REQUIRE(gen.get_team(r, 1).tag == "ex-KSL");
    for (const auto division : {team_division::academy, team_division::female})
    {
        r.division = division;
        bool whole = false;
        for (std::uint64_t s = 0; s < 50; ++s)
        {
            r.parent_tag = "KSL";
            const auto given = gen.get_team(r, s);
            REQUIRE(given.tag.starts_with("K"));
            whole = whole || given.tag.starts_with("KSL");
            // The name is drawn as without it: only the tag is built on it.
            r.parent_tag.reset();
            REQUIRE(gen.get_team(r, s).short_name == given.short_name);
        }
        REQUIRE(whole);
    }
}

// ---------------------------------------------------------------------------
// Errors (design section 9)
// ---------------------------------------------------------------------------

TEST_CASE("invalid requests", "[errors]")
{
    const auto& gen = shared_generator();
    auto bad = [&](auto&& edit)
    {
        esports_team_request r;
        edit(r);
        REQUIRE_THROWS_AS(gen.get_team(r, 1), std::invalid_argument);
    };
    bad([](esports_team_request& r) { r.country = "XX"; });
    bad([](esports_team_request& r) { r.language = "tr"; });
    bad([](esports_team_request& r) { r.tag_length = std::uint8_t{1}; });
    bad([](esports_team_request& r) { r.tag_length = std::uint8_t{6}; });
    bad([](esports_team_request& r) { r.max_length = 2; });
    bad([](esports_team_request& r) { r.parent = "Kestrel"; }); // a parent needs a division
    bad([](esports_team_request& r) { r.parent_tag = "KST"; });  // a parent_tag needs a parent
    for (const auto* tag : {"K", "KESTRE", "K-S", ""})
    {
        bad([tag](esports_team_request& r) {
            r.parent = "Kestrel";
            r.division = team_division::academy;
            r.parent_tag = tag;
        });
    }
    bad([](esports_team_request& r) { r.shape = team_shape::sponsor; r.sponsors = false; });
    bad([](esports_team_request& r) { r.shape = team_shape::club; r.clubs = false; });
    bad([](esports_team_request& r) { r.shape = team_shape::joke; r.jokes = false; });
    bad([](esports_team_request& r) { r.shape = team_shape::latin; r.language = "pt"; });
    bad([](esports_team_request& r) { r.language = "la"; r.shape = team_shape::word; });
}

// ---------------------------------------------------------------------------
// Leagues
// ---------------------------------------------------------------------------

TEST_CASE("a league of 256 has no two names or tags alike", "[league]")
{
    const auto& gen = shared_generator();
    dasmig::league_request lr;
    lr.count = 256;
    lr.academies = 0.1;
    const auto league = gen.get_league(lr, 7);
    REQUIRE(league.size() == 256 + 26);
    std::set<std::string> names;
    std::set<std::string> tags;
    for (const auto& t : league)
    {
        REQUIRE(names.insert(dasmig::esportsteamgen_detail::fold(t.short_name)).second);
        REQUIRE(tags.insert(dasmig::esportsteamgen_detail::fold_tag(t.tag)).second);
        REQUIRE_FALSE(gen.is_real(t.short_name));
    }
    // Tiers in ranking order: 30, 70, 150 and 126 of 376, by the largest remainder.
    std::map<team_tier, int> tiers;
    for (std::size_t i = 0; i < 256; ++i) ++tiers[league[i].tier];
    REQUIRE(tiers[team_tier::elite] == 20);
    REQUIRE(tiers[team_tier::pro] == 48);
    REQUIRE(tiers[team_tier::challenger] == 102);
    REQUIRE(tiers[team_tier::amateur] == 86);
    for (std::size_t i = 1; i < 256; ++i) REQUIRE(league[i - 1].tier <= league[i].tier);
    for (std::size_t i = 256; i < league.size(); ++i)
    {
        REQUIRE(league[i].division == team_division::academy);
        REQUIRE(league[i].parent);
    }
}

TEST_CASE("a league's main teams replay with get_team", "[league][seed]")
{
    const auto& gen = shared_generator();
    dasmig::league_request lr;
    lr.count = 32;
    lr.team.country = "PL";
    const auto league = gen.get_league(lr, 11);
    REQUIRE(league.size() == 32);
    for (const auto& t : league)
    {
        REQUIRE(t.region == team_region::europe);
        auto r = lr.team;
        r.tier = t.tier;
        REQUIRE(gen.get_team(r, t.seed()).to_json() == t.to_json());
    }
    REQUIRE(gen.get_league(lr, 11).size() == 32);
}

TEST_CASE("league shares and errors", "[league]")
{
    const auto& gen = shared_generator();
    dasmig::league_request lr;
    lr.count = 40;
    lr.tier_shares = std::array<double, 4>{1, 0, 0, 0};
    lr.region_shares = std::array<double, 3>{0, 0, 1};
    for (const auto& t : gen.get_league(lr, 3))
    {
        REQUIRE(t.tier == team_tier::elite);
        REQUIRE(t.region == team_region::asia);
    }
    REQUIRE(gen.get_league({.count = 0}, 1).empty());
    dasmig::league_request bad;
    bad.academies = 2;
    REQUIRE_THROWS_AS(gen.get_league(bad, 1), std::invalid_argument);
    bad = {};
    bad.tier_shares = std::array<double, 4>{0, 0, 0, 0};
    REQUIRE_THROWS_AS(gen.get_league(bad, 1), std::invalid_argument);
    bad = {};
    bad.team.division = team_division::academy;
    REQUIRE_THROWS_AS(gen.get_league(bad, 1), std::invalid_argument);
    // Latin names (about a thousand) cannot fill a league of 3,000.
    bad = {};
    bad.count = 3000;
    bad.team.shape = team_shape::latin;
    REQUIRE_THROWS_AS(gen.get_league(bad, 1), std::invalid_argument);
}

// ---------------------------------------------------------------------------
// Conversion and JSON
// ---------------------------------------------------------------------------

TEST_CASE("string conversion and streaming give the full name", "[conversion]")
{
    const auto& gen = shared_generator();
    const auto v = gen.get_team({}, 5);
    const std::string s = v;
    std::ostringstream os;
    os << v;
    REQUIRE(s == v.full_name);
    REQUIRE(os.str() == v.full_name);
}

TEST_CASE("to_json and signature", "[json]")
{
    const auto& gen = shared_generator();
    const auto v = gen.get_team({}, 99);
    REQUIRE(v.signature().seed == 99);
    REQUIRE(v.signature().data == gen.data_hash());
    const auto json = v.to_json();
    REQUIRE(json.starts_with(R"({"short_name":")"));
    REQUIRE(json.find(R"("parent":null)") != std::string::npos);
    REQUIRE(json.find(R"("signature":{"seed":"0000000000000063")") != std::string::npos);
    dasmig::core::json_writer w;
    w.begin_array();
    v.to_json(w);
    w.end_array();
    REQUIRE(w.str() == "[" + json + "]");
    esports_team_request r;
    r.division = team_division::former;
    const std::string parent_field = std::string{R"("parent":")"} + v.short_name + '"';
    REQUIRE(gen.get_team(r, 99).to_json().find(parent_field) != std::string::npos);
}

TEST_CASE("enum names read back", "[conversion]")
{
    for (std::size_t i = 0; i < 13; ++i)
    {
        const auto s = static_cast<team_shape>(i);
        REQUIRE(dasmig::parse_team_shape(dasmig::to_string(s)) == s);
    }
    REQUIRE(dasmig::parse_team_region("asia") == team_region::asia);
    REQUIRE(dasmig::parse_team_tier("pro") == team_tier::pro);
    REQUIRE(dasmig::parse_team_division("female") == team_division::female);
    REQUIRE_FALSE(dasmig::parse_team_shape("sponsored"));
}

// ---------------------------------------------------------------------------
// Known answers (rule 2): the same seed and data give these exact results on
// every compiler and platform. A change here is a change of output.
// ---------------------------------------------------------------------------

TEST_CASE("known answers for fixed seeds", "[kat]")
{
    dasmig::estg gen;
    gen.load(std::filesystem::path{"resources/lite"});
    if (!gen.has_data()) gen.load(std::filesystem::path{"../resources/lite"});
    REQUIRE(gen.has_data());
    REQUIRE(gen.data_hash() == KAT_DATA_HASH);

    REQUIRE(gen.get_team({}, 1).to_json() == KAT_1);
    esports_team_request br;
    br.country = "BR";
    br.tier = team_tier::elite;
    REQUIRE(gen.get_team(br, 3).to_json() == KAT_3);
    esports_team_request academy;
    academy.division = team_division::academy;
    REQUIRE(gen.get_team(academy, 5).to_json() == KAT_5);

    std::uint64_t h = 0xcbf29ce484222325ULL;
    for (std::uint64_t s = 0; s < 10000; ++s)
    {
        esports_team_request r;
        r.tier = static_cast<team_tier>(s % 4);
        h = dasmig::core::hash_combine(h, dasmig::core::fnv1a64(gen.get_team(r, s).to_json()));
    }
    REQUIRE(h == KAT_10000);

    std::uint64_t lh = 0xcbf29ce484222325ULL;
    for (const auto& t : gen.get_league({.count = 64, .academies = 0.25}, 2026))
    {
        lh = dasmig::core::hash_combine(lh, dasmig::core::fnv1a64(t.to_json()));
    }
    REQUIRE(lh == KAT_LEAGUE);
}

// ---------------------------------------------------------------------------
// Extending data (rule 8)
// ---------------------------------------------------------------------------

TEST_CASE("extend adds and removes words", "[extend]")
{
    auto gen = make_loaded_generator();
    const auto base_hash = gen.data_hash();
    const auto before = gen.get_team({}, 7);

    // A new word kind, and the only template of the word shape drawing it.
    gen.extend_from_string(dasmig::esports_team_table::words,
                           "language\tkind\tscope\tword\tweight\nen\tbird_of_test\t*\tKestrelmaru\t1\n", "mod.tsv");
    REQUIRE(gen.data_hash() != base_hash);
    REQUIRE(gen.layers(dasmig::esports_team_table::words).size() == 2);
    gen.extend_from_string(dasmig::esports_team_table::templates,
                           "shape\tlanguage\tscope\ttemplate\tweight\nword\ten\t*\t{noun}\t0\n"
                           "word\ten\t*\t{creature}\t0\nword\ten\t*\t{bird_of_test}\t1\n",
                           "only.tsv");
    esports_team_request r;
    r.shape = team_shape::word;
    for (std::uint64_t s = 0; s < 20; ++s)
    {
        REQUIRE(dasmig::esportsteamgen_detail::fold(gen.get_team(r, s).short_name) == "kestrelmaru");
    }
    // Removing the word leaves the template without words: the layer does not fit.
    REQUIRE_THROWS_AS(gen.extend_from_string(dasmig::esports_team_table::words,
                                             "language\tkind\tscope\tword\tdisabled\nen\tbird_of_test\t*\tKestrelmaru\t1\n",
                                             "remove.tsv"),
                      std::invalid_argument);

    // A layer can add a real name: is_real then refuses it.
    REQUIRE_FALSE(gen.is_real("Kestrel Quantum"));
    const auto h = dasmig::core::fnv1a64(dasmig::esportsteamgen_detail::fold("Kestrel Quantum"));
    gen.extend_from_string(dasmig::esports_team_table::real, std::format("kind\thash\nname\t{:016x}\n", h), "real.tsv");
    REQUIRE(gen.is_real("Kestrel Quantum"));

    // Reloading the base drops every layer.
    REQUIRE(gen.load(dasmig::dataset::lite));
    REQUIRE(gen.data_hash() == base_hash);
    REQUIRE(gen.get_team({}, 7).to_json() == before.to_json());
}

// ---------------------------------------------------------------------------
// Emblem symbols
// ---------------------------------------------------------------------------

TEST_CASE("a name reports the symbol of its head word", "[symbol]")
{
    auto gen = make_loaded_generator();
    using T = dasmig::esports_team_table;
    REQUIRE(gen.symbol_family("wolf") == "canine");
    REQUIRE(gen.symbol_family("lightning") == "nature");
    REQUIRE_FALSE(gen.symbol_family("unicorn"));

    gen.extend_from_string(T::words,
                           "language\tkind\tscope\tword\tweight\tsymbol\n"
                           "en\tsky_of_test\t*\tStormtest\t1\tstorm\n"
                           "en\tbird_of_test\t*\tHawktest\t1\thawk\n"
                           "en\tplain_of_test\t*\tPlaintest\t1\t\n",
                           "symbols.tsv");
    const std::vector<std::string> tests{"{sky_of_test} {bird_of_test}", "{bird_of_test} {sky_of_test}",
                                         "{sky_of_test} {plain_of_test}", "{plain_of_test}"};
    const auto symbol_of = [&](std::string_view tmpl)
    {
        std::string layer = "shape\tlanguage\tscope\ttemplate\tweight\nword\ten\t*\t{noun}\t0\n"
                            "word\ten\t*\t{creature}\t0\n";
        for (const auto& t : tests) layer += std::format("word\ten\t*\t{}\t{}\n", t, t == tmpl ? 1 : 0);
        gen.extend_from_string(T::templates, layer, "only.tsv");
        esports_team_request r;
        r.shape = team_shape::word;
        return gen.get_team(r, 11).symbol;
    };
    // The last word with a symbol, else an earlier one; none when no word has one.
    REQUIRE(symbol_of("{sky_of_test} {bird_of_test}") == "hawk");
    REQUIRE(symbol_of("{bird_of_test} {sky_of_test}") == "storm");
    REQUIRE(symbol_of("{sky_of_test} {plain_of_test}") == "storm");
    REQUIRE_FALSE(symbol_of("{plain_of_test}"));
    REQUIRE(gen.get_team({.shape = team_shape::word}, 11).to_json().find(R"("symbol":null)") != std::string::npos);
}

TEST_CASE("symbols in the shipped data", "[symbol]")
{
    auto gen = make_loaded_generator();
    std::size_t with = 0;
    for (std::uint64_t s = 0; s < 4000; ++s)
    {
        esports_team_request r;
        r.tier = static_cast<team_tier>(s % 4);
        const auto t = gen.get_team(r, s);
        if (!t.symbol) continue;
        ++with;
        REQUIRE(gen.symbol_family(*t.symbol));
        REQUIRE(t.to_json().find(std::format(R"("symbol":"{}")", *t.symbol)) != std::string::npos);
    }
    // A first count gave about a third of names a symbol (csgo-manager's emblems design 2.3).
    REQUIRE(with > 800);
    REQUIRE(with < 2000);

    // Jokes (whose CS words have symbols), coined words, sponsors and clubs have none.
    for (const auto shape : {team_shape::joke, team_shape::coined, team_shape::sponsor, team_shape::club})
    {
        esports_team_request r;
        r.shape = shape;
        for (std::uint64_t s = 0; s < 300; ++s) REQUIRE_FALSE(gen.get_team(r, s).symbol);
    }
    // A division has its main team's symbol.
    const auto league = gen.get_league({.count = 64, .academies = 0.5}, 2026);
    std::map<std::string, std::optional<std::string>> main_symbol;
    for (const auto& t : league)
    {
        if (t.division == team_division::main) main_symbol[t.short_name] = t.symbol;
    }
    std::size_t divisions = 0;
    for (const auto& t : league)
    {
        if (t.division == team_division::main) continue;
        ++divisions;
        REQUIRE(main_symbol.at(*t.parent) == t.symbol);
    }
    REQUIRE(divisions > 0);
}

TEST_CASE("a name reports whether it is letters and digits alone", "[letters]")
{
    auto gen = make_loaded_generator();
    using T = dasmig::esports_team_table;
    const auto is_alnum = [](std::string_view text)
    {
        return std::ranges::all_of(text, [](char c)
                                   { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); });
    };
    // Every acronym is its initials.
    for (std::uint64_t s = 0; s < 300; ++s)
    {
        const auto t = gen.get_team({.shape = team_shape::acronym}, s);
        REQUIRE(t.letters);
        REQUIRE(is_alnum(t.short_name));
        REQUIRE(t.to_json().find(R"("letters":true)") != std::string::npos);
    }
    // Letters and digits: "L7" and "9z" are, "9Wolves" and "7 Kings" are not.
    std::size_t yes = 0;
    std::size_t no = 0;
    for (std::uint64_t s = 0; s < 600; ++s)
    {
        const auto t = gen.get_team({.shape = team_shape::alphanumeric}, s);
        if (t.letters)
        {
            ++yes;
            REQUIRE(is_alnum(t.short_name));
        }
        else
        {
            ++no;
        }
    }
    REQUIRE(yes > 0);
    REQUIRE(no > 0);
    // No other shape is.
    for (const auto shape : {team_shape::word, team_shape::compound, team_shape::coined, team_shape::joke,
                             team_shape::sponsor, team_shape::club})
    {
        for (std::uint64_t s = 0; s < 100; ++s) REQUIRE_FALSE(gen.get_team({.shape = shape}, s).letters);
    }
    // From the template, never the name: "{L}{L}" is, "{L}-{d}" and "{d}{noun}" are not.
    const auto letters_of = [&](std::string_view tmpl)
    {
        std::string layer = "shape\tlanguage\tscope\ttemplate\tweight\n";
        for (const std::string_view t : {"{L}{d}", "{d}{l}", "{L}{d}{d}", "{L}{d}{L}", "{d}{noun}", "{n} {creature}",
                                         "{noun}{d}", "{n}", "{d}{coined}", "{L}{L}", "{L}-{d}"})
        {
            layer += std::format("alphanumeric\ten\t*\t{}\t{}\n", t, t == tmpl ? 1 : 0);
        }
        gen.extend_from_string(T::templates, layer, "only.tsv");
        return gen.get_team({.shape = team_shape::alphanumeric}, 7).letters;
    };
    REQUIRE(letters_of("{L}{L}"));
    REQUIRE(letters_of("{n}"));
    REQUIRE_FALSE(letters_of("{L}-{d}"));
    REQUIRE_FALSE(letters_of("{d}{noun}"));
}

TEST_CASE("a division has its main team's letters", "[letters]")
{
    auto gen = make_loaded_generator();
    const auto league = gen.get_league({.count = 64, .academies = 0.5}, 2026);
    std::map<std::string, bool> main_letters;
    for (const auto& t : league)
    {
        if (t.division == team_division::main) main_letters[t.short_name] = t.letters;
    }
    for (const auto& t : league)
    {
        if (t.division != team_division::main) REQUIRE(main_letters.at(*t.parent) == t.letters);
    }
}

TEST_CASE("a symbol must be known and well formed", "[symbol][errors]")
{
    auto gen = make_loaded_generator();
    const auto hash = gen.data_hash();
    using T = dasmig::esports_team_table;
    REQUIRE_THROWS_AS(
        gen.extend_from_string(T::words, "language\tkind\tscope\tword\tweight\tsymbol\nen\tnoun\t*\tX\t1\tWolf\n", "a"),
        dasmig::core::tsv_error);
    REQUIRE_THROWS_AS(
        gen.extend_from_string(T::words, "language\tkind\tscope\tword\tweight\tsymbol\nen\tnoun\t*\tX\t1\tunicorn\n", "b"),
        std::invalid_argument);
    REQUIRE_THROWS_AS(gen.extend_from_string(T::symbols, "symbol\tfamily\nunicorn\t\n", "c"), dasmig::core::tsv_error);
    REQUIRE(gen.data_hash() == hash);

    // A new symbol, then a word that stands for it.
    gen.extend_from_string(T::symbols, "symbol\tfamily\nunicorn\tmyth\n", "d");
    REQUIRE(gen.symbol_family("unicorn") == "myth");
    gen.extend_from_string(T::words, "language\tkind\tscope\tword\tweight\tsymbol\nen\tnoun\t*\tX\t1\tunicorn\n", "e");
}

TEST_CASE("a bad layer is rejected and leaves the data unchanged", "[extend][errors]")
{
    auto gen = make_loaded_generator();
    const auto hash = gen.data_hash();
    using T = dasmig::esports_team_table;
    REQUIRE_THROWS_AS(gen.extend_from_string(T::words, "language\tkind\tscope\tword\tweight\nen\tnoun\t*\tX\theavy\n", "a"),
                      dasmig::core::tsv_error);
    REQUIRE_THROWS_AS(gen.extend_from_string(T::words, "language\tkind\tscope\tword\tweight\ntr\tnoun\t*\tX\t1\n", "b"),
                      dasmig::core::tsv_error);
    REQUIRE_THROWS_AS(gen.extend_from_string(T::shapes, "region\ttier\tshape\tweight\nmars\telite\tword\t1\n", "c"),
                      dasmig::core::tsv_error);
    REQUIRE_THROWS_AS(gen.extend_from_string(T::real, "kind\thash\nname\tnothex\n", "d"), dasmig::core::tsv_error);
    // A tag mark that would take a division's tag past 5 characters; a club language that is not one of ours.
    REQUIRE_THROWS_AS(gen.extend_from_string(T::divisions, "division\tsuffix\ttag_mark\tweight\nfemale\tfe\tFEMS\t1\n", "g"),
                      dasmig::core::tsv_error);
    REQUIRE_THROWS_AS(gen.extend_from_string(T::countries, "country\tregion\tclub_language\nEE\teurope\tet\n", "h"),
                      dasmig::core::tsv_error);
    REQUIRE_THROWS_AS(gen.extend_from_string(T::templates, "shape\tlanguage\tscope\ttemplate\tweight\nword\ten\t*\t{noun\t1\n", "e"),
                      dasmig::core::tsv_error);
    // A template whose words do not exist does not fit the tables.
    REQUIRE_THROWS_AS(gen.extend_from_string(T::templates, "shape\tlanguage\tscope\ttemplate\tweight\nword\ten\t*\t{nothing}\t1\n", "f"),
                      std::invalid_argument);
    REQUIRE_THROWS_AS(gen.extend(std::filesystem::path{"other.tsv"}), std::exception);
    REQUIRE(gen.data_hash() == hash);
    REQUIRE(gen.layers(T::words).size() == 1);
}

#ifdef DASMIG_ESPORTS_TEAM_NAME_EMBED
TEST_CASE("compiled-in data needs no files and matches them", "[embed]")
{
    const auto old_cwd = std::filesystem::current_path();
    const auto tmp = std::filesystem::temp_directory_path() / "estg_embed_dir";
    std::filesystem::create_directories(tmp);
    std::filesystem::current_path(tmp);
    dasmig::estg gen;
    const bool loaded = gen.load(dasmig::dataset::lite);
    std::filesystem::current_path(old_cwd);
    std::filesystem::remove_all(tmp);

    REQUIRE(loaded);
    REQUIRE(gen.layers(dasmig::esports_team_table::words).front().source == "embedded:lite/words.tsv");
    REQUIRE(gen.data_hash() == KAT_DATA_HASH); // same as the files
    REQUIRE(gen.get_team({}, 1).to_json() == KAT_1);
}
#endif

// ---------------------------------------------------------------------------
// Batch generation
// ---------------------------------------------------------------------------

TEST_CASE("team batch: items equal the single calls for any thread count", "[batch]")
{
    auto gen = make_loaded_generator();
    const esports_team_request request{};
    const auto batch = gen.get_team_batch(request, {.count = 200, .threads = 1}, 77);
    REQUIRE(batch.size() == 200);
    for (std::uint64_t i = 0; i < batch.size(); ++i)
    {
        REQUIRE(batch[i].to_json() == gen.get_team(request, dasmig::core::item_seed(77, i)).to_json());
    }
    const auto tail = gen.get_team_batch(request, {.count = 100, .first = 100, .threads = 4}, 77);
    for (std::size_t i = 0; i < tail.size(); ++i) REQUIRE(tail[i].to_json() == batch[100 + i].to_json());
    for (const std::size_t threads : {2U, 7U, 0U})
    {
        const auto other = gen.get_team_batch(request, {.count = 200, .threads = threads}, 77);
        for (std::size_t i = 0; i < other.size(); ++i) REQUIRE(other[i].to_json() == batch[i].to_json());
    }
    REQUIRE(gen.get_team_batch(request, {.count = 5}).size() == 5);
}

TEST_CASE("team batch: unique names", "[batch]")
{
    const auto& gen = shared_generator();
    const auto batch = gen.get_team_batch({}, {.count = 500, .threads = 3, .unique = dasmig::estg::unique_names()}, 9);
    std::set<std::string> names;
    for (const auto& t : batch) REQUIRE(names.insert(dasmig::esportsteamgen_detail::fold(t.short_name)).second);
}

TEST_CASE("team batch: streaming gives the same items in order", "[batch]")
{
    auto gen = make_loaded_generator();
    const esports_team_request request{};
    const auto batch = gen.get_team_batch(request, {.count = 300, .first = 10, .threads = 3}, 5);
    std::uint64_t next = 10;
    std::size_t seen = 0;
    gen.for_each_team(request, {.count = 300, .first = 10, .threads = 3}, 5,
                      [&](std::uint64_t index, const dasmig::esports_team& item)
                      {
                          REQUIRE(index == next);
                          REQUIRE(item.to_json() == batch[seen].to_json());
                          ++next;
                          ++seen;
                      });
    REQUIRE(seen == batch.size());
}

TEST_CASE("team batch: known answer of 10,000 items", "[batch][kat]")
{
    auto gen = make_loaded_generator();
    std::uint64_t hash = 0xcbf29ce484222325ULL;
    gen.for_each_team({}, {.count = 10000, .threads = 4}, 1,
                      [&](std::uint64_t, const dasmig::esports_team& item)
                      { hash = dasmig::core::hash_combine(hash, dasmig::core::fnv1a64(item.to_json())); });
    REQUIRE(hash == KAT_BATCH);
}
