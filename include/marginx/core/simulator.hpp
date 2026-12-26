#pragma once
#include "marginx/core/circuit.hpp"
#include "marginx/core/judgement.hpp"

#include <string>
#include <variant>

namespace marginx {

enum class FailureKind { NotFound, Exited, TimedOut, BadOutput };

struct SimulationFailure {
    FailureKind kind;
    std::string detail;
};
using SimulationResult = std::variant<Waveforms, SimulationFailure>;

class Simulator {
public:
    virtual ~Simulator() = default;
    // 複数スレッドから同時に呼べること
    virtual SimulationResult run(const Circuit&, const Values&) const = 0;
};

}
