#pragma once
#include "marginx/core/margin.hpp"
#include "marginx/core/simulator.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace marginx {

struct Session {
    const Simulator& simulator;
    JudgementSpec spec;
    unsigned jobs = 1;
    std::function<void(const std::string&)> log = [](const std::string&) {};
    std::function<void(std::size_t done, std::size_t total)> progress = [](std::size_t, std::size_t) {};
};

// 実行に失敗したら SimulationError を投げる
Verdict check(const Session&, const Circuit&, const Values&);

// 元の回路が動作しなければ nullopt
std::optional<Margins> measure_margins(const Session&, const Circuit&, MarginMethod, bool sync);

struct Optimized {
    Circuit circuit;
    Margins margins;
};

// 元の回路が動作しなければ nullopt
std::optional<Optimized> optimize_cmm(const Session&, const Circuit&);

struct CgmOptions {
    ScoreWeights weights;
    std::uint64_t seed = 0;
    unsigned iterations = 500;
    unsigned samples = 100;
    double failure_weight = 0;
};
std::optional<Optimized> optimize_cgm(const Session&, const Circuit&, const CgmOptions&);

}
