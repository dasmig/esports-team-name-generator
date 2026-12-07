#include "../dasmig/esportsteamgen.hpp"
#include <cstdint>
#include <iostream>

int main()
{
    // The singleton loads the lite tier (compiled in, or from resources/).
    auto& gen = dasmig::estg::instance();
    if (!gen.has_data())
    {
        std::cerr << "Could not load the esports team data.\n";
        return 1;
    }

    std::cout << "Random teams:\n";
    for (int i = 0; i < 5; ++i)
    {
        const auto t = gen.get_team();
        std::cout << "  [" << t.tag << "] " << t.full_name << '\n';
    }

    std::cout << "\nA Brazilian elite team, seed 42:\n  " << [&] {
        dasmig::esports_team_request r;
        r.country = "BR";
        r.tier = dasmig::team_tier::elite;
        return gen.get_team(r, std::uint64_t{42}).to_json();
    }() << '\n';

    std::cout << "\nA league of 8 with academies:\n";
    for (const auto& t : gen.get_league({.count = 8, .academies = 0.25}, 7))
    {
        std::cout << "  " << to_string(t.tier) << "  [" << t.tag << "] " << t.full_name << '\n';
    }

    std::cout << "\nIs \"Natus Vincere\" real? " << (gen.is_real("Natus Vincere") ? "yes" : "no")
              << "; a tag for \"Iron Wolves\": " << gen.get_tag("Iron Wolves", 2) << '\n';
    return 0;
}
