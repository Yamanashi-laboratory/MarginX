#include "marginx/app/analysis.hpp"

#include "marginx/core/errors.hpp"
#include "marginx/core/optimize.hpp"
#include "marginx/support/parallel.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <iomanip>
#include <numeric>
#include <sstream>

namespace marginx {
namespace {

bool passes(const Session& session, const Circuit& circuit, const Values& values) {
    return std::holds_alternative<Pass>(check(session, circuit, values));
}

std::string percent(double value) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(2) << value << " %";
    return out.str();
}

std::string describe(const Circuit& circuit, const Margins& margins) {
    std::string text;
    for (const bool bias : {false, true}) {
        if (const auto id = critical_element(circuit, margins, bias)) {
            text += std::string(text.empty() ? "" : ", ") + (bias ? "bias margin " : "critical margin ") +
                    percent(margins[*id].smaller_side()) + " (" + circuit.elements[*id].name + ")";
        }
    }
    return text;
}

}

Verdict check(const Session& session, const Circuit& circuit, const Values& values) {
    const SimulationResult result = session.simulator.run(circuit, values);
    if (const auto* failure = std::get_if<SimulationFailure>(&result)) throw SimulationError(failure->detail);
    return judge(std::get<Waveforms>(result), session.spec);
}

std::optional<Margins> measure_margins(const Session& session, const Circuit& circuit, MarginMethod method, bool sync) {
    if (!passes(session, circuit, circuit.nominal())) return std::nullopt;
    Margins margins(circuit.elements.size());
    const Operates operates = [&](const Values& values) { return passes(session, circuit, values); };
    parallel_for(
        margins.size(), session.jobs, [&](std::size_t i) { margins[i] = find_margin(circuit, i, method, sync, operates); },
        [&](std::size_t done) { session.progress(done, margins.size()); });
    return margins;
}

std::optional<Optimized> optimize_cmm(const Session& session, const Circuit& initial) {
    constexpr int trials = 10;
    auto margins = measure_margins(session, initial, MarginMethod::Bisect, false);
    if (!margins) return std::nullopt;
    Optimized current{initial, std::move(*margins)};
    session.log("initial: " + describe(current.circuit, current.margins));

    std::optional<ElementId> previous;
    for (int trial = 1; trial <= trials; trial++) {
        const auto id = critical_element(current.circuit, current.margins, false);
        if (!id) throw InputError("the critical margin method needs a target other than voltage and current sources");
        const std::string& name = current.circuit.elements[*id].name;
        if (id == previous) {
            session.log(name + " is the critical element again.");
            break;
        }
        if (current.circuit.elements[*id].fixed) {
            session.log("can't change " + name + " (*FIX).");
            break;
        }
        previous = id;
        Circuit next = apply_values(current.circuit, center_element(current.circuit, *id, current.margins[*id]));
        auto next_margins = measure_margins(session, next, MarginMethod::Bisect, false);
        if (!next_margins) {
            session.log("the circuit stopped working after moving " + name + "; the previous one is kept.");
            break;
        }
        current = {std::move(next), std::move(*next_margins)};
        session.log("trial " + std::to_string(trial) + ": moved " + current.circuit.elements[*id].name + ", " +
                    describe(current.circuit, current.margins));
    }
    return current;
}

std::optional<Optimized> optimize_cgm(const Session& session, const Circuit& initial, const CgmOptions& options) {
    constexpr std::size_t history_size = 5;
    constexpr double yield_goal = 0.6;  // 直近の平均歩留まりがこれに達したら、ばらつきを広げる
    constexpr double sigma_step = 0.01;
    constexpr unsigned patience = 100;  // 達しない反復がこれだけ続いたら終える

    auto margins = measure_margins(session, initial, MarginMethod::Bisect, false);
    if (!margins) return std::nullopt;
    Optimized best{initial, std::move(*margins)};
    double best_score = score(best.circuit, best.margins, options.weights);
    session.log("initial: " + describe(best.circuit, best.margins));

    const auto critical = critical_element(best.circuit, best.margins, false);
    const double half = critical ? std::round(std::clamp(best.margins[*critical].smaller_side(), 0.0, 100.0) / 2) : 50;
    double sigma = std::max(half / 100, sigma_step);

    Circuit current = initial;
    const auto consider_current = [&] {
        auto measured = measure_margins(session, current, MarginMethod::Bisect, false);
        if (!measured) {
            session.log("candidate: does not operate");
            return;
        }
        const double candidate = score(current, *measured, options.weights);
        session.log("candidate: " + describe(current, *measured) + (candidate > best_score ? "  <- best" : ""));
        if (candidate > best_score) {
            best_score = candidate;
            best = {current, std::move(*measured)};
        }
    };

    std::deque<double> history(history_size, 0);
    unsigned stagnant = 0;
    bool measured_last = true;
    for (unsigned iteration = 0; iteration < options.iterations && stagnant < patience; iteration++) {
        std::vector<Sample> samples(options.samples);
        parallel_for(samples.size(), session.jobs, [&](std::size_t i) {
            samples[i].values =
                draw_sample(current, sigma, options.seed, iteration, static_cast<std::uint32_t>(i));
            const Circuit sampled = apply_values(current, samples[i].values);
            samples[i].passed = passes(session, sampled, sampled.nominal());
        });
        const auto passed = std::count_if(samples.begin(), samples.end(), [](const Sample& s) { return s.passed; });
        const double yield = static_cast<double>(passed) / static_cast<double>(samples.size());
        history.pop_front();
        history.push_back(yield);
        const double average = std::accumulate(history.begin(), history.end(), 0.0) / history_size;
        session.log("iteration " + std::to_string(iteration + 1) + ": yield " + percent(yield * 100) + ", average " +
                    percent(average * 100) + ", sigma " + percent(sigma * 100));

        current = apply_values(current, cgm_update(current, samples, options.failure_weight));
        measured_last = false;
        stagnant++;
        if (average + 1e-9 >= yield_goal) {
            sigma += sigma_step;
            consider_current();
            measured_last = true;
            history.assign(history_size, 0);
            stagnant = 0;
        }
    }
    if (!measured_last) consider_current();
    return best;
}

}
