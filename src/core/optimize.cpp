#include "marginx/core/optimize.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <random>

namespace marginx {
namespace {

constexpr double global_sigma = 0.01;
constexpr std::uint32_t global_stream = 0xffffffffu; // サンプル番号と重ならない番号

std::mt19937_64 generator(std::uint64_t seed, std::uint32_t iteration, std::uint32_t index) {
    std::seed_seq sequence{static_cast<std::uint32_t>(seed), static_cast<std::uint32_t>(seed >> 32), iteration, index};
    return std::mt19937_64(sequence);
}

void synchronize(const Circuit& circuit, Values& values, ElementId source) {
    const int group = circuit.elements[source].sync_group;
    if (group == 0) return;
    for (ElementId i = 0; i < values.size(); i++) {
        if (circuit.elements[i].sync_group == group && !circuit.elements[i].fixed) values[i] = values[source];
    }
}

}

double limit_value(const Element& element, double value) {
    if (element.min) value = std::max(value, *element.min);
    if (element.max) value = std::min(value, *element.max);
    return value;
}

double round_value(double value) {
    if (value == 0) return 0;
    const double scale = std::pow(10, 5 - std::floor(std::log10(std::abs(value))));
    return std::round(value * scale) / scale;
}

Values center_element(const Circuit& circuit, ElementId id, const Margin& margin) {
    Values values = circuit.nominal();
    values[id] = round_value(limit_value(circuit.elements[id], (margin.lower.value + margin.upper.value) / 2));
    synchronize(circuit, values, id);
    return values;
}

Values draw_sample(const Circuit& circuit, double local_sigma, std::uint64_t seed, std::uint32_t iteration,
                   std::uint32_t index) {
    // 同じ反復のサンプルは、素子の種類ごとに共通のばらつきを持つ
    std::array<double, element_kind_count> global{};
    std::mt19937_64 global_random = generator(seed, iteration, global_stream);
    std::normal_distribution<> global_factor(1, global_sigma);
    for (double& factor : global) factor = std::abs(global_factor(global_random));

    std::mt19937_64 random = generator(seed, iteration, index);
    std::normal_distribution<> local_factor(1, local_sigma);
    Values values = circuit.nominal();
    for (ElementId i = 0; i < values.size(); i++) {
        const Element& element = circuit.elements[i];
        if (element.fixed) continue;
        values[i] *= std::abs(local_factor(random)) * global[static_cast<std::size_t>(element.kind)];
        if (element.kind == ElementKind::Coupling) values[i] = std::clamp(values[i], -1.0, 1.0);
        synchronize(circuit, values, i);
    }
    return values;
}

Values cgm_update(const Circuit& circuit, const std::vector<Sample>& samples, double failure_weight) {
    const Values current = circuit.nominal();
    Values passed(current.size()), failed(current.size());
    std::size_t passes = 0;
    for (const Sample& sample : samples) {
        passes += sample.passed;
        Values& sum = sample.passed ? passed : failed;
        for (ElementId i = 0; i < sum.size(); i++) sum[i] += sample.values[i];
    }
    if (passes == 0) return current;

    const std::size_t failures = samples.size() - passes;
    const double lambda = failure_weight * static_cast<double>(failures) / static_cast<double>(samples.size());
    Values next = current;
    for (ElementId i = 0; i < next.size(); i++) {
        if (circuit.elements[i].fixed) continue;
        double value = passed[i] / static_cast<double>(passes);
        if (failures != 0) value += lambda * (current[i] - failed[i] / static_cast<double>(failures));
        next[i] = round_value(limit_value(circuit.elements[i], value));
    }
    return next;
}

}
