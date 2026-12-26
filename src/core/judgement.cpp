#include "marginx/core/judgement.hpp"

#include "marginx/core/errors.hpp"

#include <cmath>

namespace marginx {

Verdict judge(const Waveforms& waves, const JudgementSpec& spec) {
    constexpr double pi = 3.14159265358979323846;
    if (waves.phase.size() != spec.size()) {
        throw InputError("the circuit prints " + std::to_string(waves.phase.size()) +
                         " value(s) but the judgement file has " + std::to_string(spec.size()) + " element(s)");
    }
    const double start = waves.time_ps.at(0);
    const double step = waves.time_ps.at(1) - start;
    const auto index = [&](double t) { return std::floor((t - start) / step + 1e-6); };

    for (std::size_t p = 0; p < spec.size(); p++) {
        const std::vector<double>& phase = waves.phase[p];
        for (std::size_t w = 0; w < spec[p].windows.size(); w++) {
            const Window& window = spec[p].windows[w];
            const double first = index(window.begin_ps), last = index(window.end_ps);
            if (first < 0 || first >= last || last > static_cast<double>(phase.size())) {
                throw InputError(spec[p].name + ": judgement window " + std::to_string(window.begin_ps) + " - " +
                                 std::to_string(window.end_ps) + " ps is outside the simulated time");
            }
            const std::size_t begin = static_cast<std::size_t>(first), end = static_cast<std::size_t>(last);
            const double threshold = window.phase_pi * pi;
            const bool starts_below = phase[begin] < threshold;
            bool crossed = false;
            for (std::size_t i = begin; i < end && !crossed; i++) {
                crossed = starts_below ? phase[i] > threshold : phase[i] < threshold;
            }
            if (crossed == window.inverted) return Violation{p, w};
        }
    }
    return Pass{};
}

}
