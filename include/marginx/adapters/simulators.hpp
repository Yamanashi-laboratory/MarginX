#pragma once
#include "marginx/core/simulator.hpp"

#include <iosfwd>
#include <string>

namespace marginx {

class JosimSimulator : public Simulator {
public:
    explicit JosimSimulator(std::string command, double timeout_seconds = 60);
    SimulationResult run(const Circuit&, const Values&) const override;

private:
    std::string command_;
    double timeout_seconds_;
};

class JsimSimulator : public Simulator {
public:
    explicit JsimSimulator(std::string command, double timeout_seconds = 60);
    SimulationResult run(const Circuit&, const Values&) const override;

private:
    std::string command_;
    double timeout_seconds_;
};

// ".print phase B1.XI10" を JSIM の ".print phase XI10_B1" にする
std::string jsim_print(const std::string& line);

SimulationResult parse_waveforms(std::istream&, bool has_header);

}
