// Benchmarks for esports-team-name-generator; see bench.hpp for the options.

#include "../dasmig/esportsteamgen.hpp"
#include "bench.hpp"

int main(int argc, char** argv)
{
    dasmig::bench::runner run{"esports-team-name-generator", argc, argv};

    run.load("load", [&] {
        dasmig::estg gen;
        return gen.load(run.tier());
    });

    dasmig::estg gen;
    if (!gen.load(run.tier())) return run.missing_tier();

    run.calls("get_team", [&](std::uint64_t seed) { return gen.get_team({}, seed); });
    run.calls("get_team to_json", [&](std::uint64_t seed) { return gen.get_team({}, seed).to_json(); });
    run.calls("get_league of 16", [&](std::uint64_t seed) { return gen.get_league({}, seed); });

    run.batches("get_team_batch", [&](std::size_t count, std::size_t threads, std::uint64_t seed) {
        return gen.get_team_batch({}, {.count = count, .threads = threads}, seed);
    });

    return run.finish();
}
