#include "marginx/core/margin.hpp"

#include "marginx/core/errors.hpp"

#include <algorithm>
#include <cmath>

namespace marginx {
namespace {

// 基準値に対する倍率 1 から limit へ向かって、動作する限界の倍率を探す
struct Edge {
    double factor;
    bool at_limit;
};

Edge bisect(double limit, const std::function<bool(double)>& operates) {
    if (operates(limit)) return {limit, true};
    double good = 1, bad = limit;
    for (int i = 0; i < 10; i++) {
        const double middle = (good + bad) / 2;
        (operates(middle) ? good : bad) = middle;
    }
    return {good, false};
}

// 先頭の桁から4桁分、刻みを1/10にしながら進む
Edge step(double limit, double magnitude, const std::function<bool(double)>& operates) {
    const double direction = limit > 1 ? 1 : -1;
    const double order = std::floor(std::log10(magnitude));
    double good = 1;
    bool limit_tested = false;
    for (int digit = 0; digit < 4; digit++) {
        const double width = std::pow(10, order - digit) / magnitude;
        while (true) {
            const double next = good + direction * width;
            if ((next - limit) * direction >= 0) {
                if (!limit_tested && operates(limit)) return {limit, true};
                limit_tested = true;
                break;
            }
            if (!operates(next)) break;
            good = next;
        }
    }
    return {good, false};
}

}

double Margin::smaller_side() const { return std::min(-lower.percent, upper.percent); }

Margin find_margin(const Circuit& circuit, ElementId id, MarginMethod method, bool sync, const Operates& operates) {
    const Element& element = circuit.elements.at(id);
    const double nominal = element.nominal;
    if (nominal == 0) throw InputError(element.name + ": the margin of a zero value is undefined");

    const auto at = [&](double factor) {
        Values values = circuit.nominal();
        values[id] = nominal * factor;
        if (sync && element.sync_group != 0) {
            for (ElementId i = 0; i < values.size(); i++) {
                if (circuit.elements[i].sync_group == element.sync_group) values[i] = nominal * factor;
            }
        }
        return operates(values);
    };
    const auto search = [&](double limit) {
        if (limit == 1) return Edge{1, true};
        return method == MarginMethod::Bisect ? bisect(limit, at) : step(limit, std::abs(nominal), at);
    };

    double largest = 2;
    if (element.kind == ElementKind::Coupling) largest = std::clamp(1 / std::abs(nominal), 1.0, 2.0);
    const Edge small = search(0.001), large = search(largest);

    const auto bound = [&](const Edge& e) {
        return Bound{nominal * e.factor, (e.factor - 1) * (nominal > 0 ? 100 : -100), e.at_limit};
    };
    return nominal > 0 ? Margin{bound(small), bound(large)} : Margin{bound(large), bound(small)};
}

std::optional<ElementId> critical_element(const Circuit& circuit, const std::vector<Margin>& margins, bool bias) {
    std::optional<ElementId> found;
    for (ElementId i = 0; i < margins.size(); i++) {
        if (is_bias(circuit.elements[i].kind) != bias) continue;
        if (!found || margins[i].smaller_side() < margins[*found].smaller_side()) found = i;
    }
    return found;
}

double score(const Circuit& circuit, const std::vector<Margin>& margins, const ScoreWeights& weights) {
    double critical = 100, bias = 100, upper = 100, lower = 100;
    for (ElementId i = 0; i < margins.size(); i++) {
        if (is_bias(circuit.elements[i].kind)) {
            bias = std::min(bias, margins[i].smaller_side());
        } else {
            critical = std::min(critical, margins[i].smaller_side());
            upper = std::min(upper, margins[i].upper.percent);
            lower = std::min(lower, -margins[i].lower.percent);
        }
    }
    return weights.critical * critical + weights.bias * bias + weights.upper * upper + weights.lower * lower;
}

}
