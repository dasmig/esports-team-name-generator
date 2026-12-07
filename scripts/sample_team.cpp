// Draws teams per region and tier and writes them, for scripts/validate_team.py
// (design section 11).
//
// Usage: sample_team <tier dir> <count> <out file>
// Writes one row per team: region, tier, shape, short name, full name, tag.
#include "dasmig/esportsteamgen.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

int main(int argc, char** argv)
{
    if (argc != 4)
    {
        std::cerr << "usage: sample_team <tier dir> <count> <out file>\n";
        return 2;
    }
    dasmig::estg gen;
    gen.load(std::filesystem::path{argv[1]});
    if (!gen.has_data())
    {
        std::cerr << "no data in " << argv[1] << "\n";
        return 1;
    }
    const auto count = std::strtoull(argv[2], nullptr, 10);
    std::ofstream out{argv[3], std::ios::binary};
    out << "region\ttier\tshape\tshort_name\tfull_name\ttag\n";
    std::uint64_t seed = 0;
    for (const auto region : {dasmig::team_region::europe, dasmig::team_region::americas, dasmig::team_region::asia})
    {
        for (const auto tier : {dasmig::team_tier::elite, dasmig::team_tier::pro, dasmig::team_tier::challenger,
                                dasmig::team_tier::amateur})
        {
            dasmig::esports_team_request r;
            r.region = region;
            r.tier = tier;
            for (std::uint64_t i = 0; i < count; ++i)
            {
                const auto t = gen.get_team(r, seed++);
                out << to_string(region) << '\t' << to_string(tier) << '\t' << to_string(t.shape) << '\t'
                    << t.short_name << '\t' << t.full_name << '\t' << t.tag << '\n';
            }
        }
    }
    return 0;
}
