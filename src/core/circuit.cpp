#include "marginx/core/circuit.hpp"

#include "marginx/core/errors.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace marginx {
namespace {

constexpr double flux_quantum = 2.067833848e-15;
constexpr double pi = 3.14159265358979323846;

void replace_spans(std::vector<std::string>& lines, std::vector<TextSpan>& spans, const std::string& text) {
    std::sort(spans.begin(), spans.end(), [](const TextSpan& a, const TextSpan& b) {
        return a.line != b.line ? a.line < b.line : a.offset < b.offset;
    });
    std::size_t line = static_cast<std::size_t>(-1);
    std::ptrdiff_t shift = 0;
    for (TextSpan& span : spans) {
        if (span.line != line) {
            line = span.line;
            shift = 0;
        }
        span.offset = static_cast<std::size_t>(static_cast<std::ptrdiff_t>(span.offset) + shift);
        lines[span.line].replace(span.offset, span.length, text);
        shift += static_cast<std::ptrdiff_t>(text.size()) - static_cast<std::ptrdiff_t>(span.length);
        span.length = text.size();
    }
}

}

Values Circuit::nominal() const {
    Values values;
    values.reserve(elements.size());
    for (const Element& e : elements) values.push_back(e.nominal);
    return values;
}

double si_multiplier(const std::string& suffix) {
    std::string s = suffix;
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
    if (s.rfind("meg", 0) == 0) return 1e6;
    switch (s.empty() ? '\0' : s[0]) {
        case 'f': return 1e-15;
        case 'p': return 1e-12;
        case 'n': return 1e-9;
        case 'u': return 1e-6;
        case 'm': return 1e-3;
        case 'k': return 1e3;
        case 'x': return 1e6;
        case 'g': return 1e9;
        case 't': return 1e12;
        default: return 1;
    }
}

std::string format_value(double value) {
    if (value == 0) return "0";
    const int digits = std::clamp(9 - static_cast<int>(std::floor(std::log10(std::abs(value)))), 0, 30);
    char buffer[400];
    std::snprintf(buffer, sizeof buffer, "%.*f", digits, value);
    std::string text = buffer;
    if (text.find('.') != std::string::npos) {
        text.erase(text.find_last_not_of('0') + 1);
        if (text.back() == '.') text.pop_back();
    }
    return text;
}

double shunt_resistance(const Circuit& circuit, const Element& junction, double area) {
    const Shunt& shunt = junction.shunt.value();
    if (shunt.rule == ShuntRule::ConstantProduct) return shunt.parameter / area;

    const auto model = circuit.models.find(junction.model);
    if (model == circuit.models.end() || !model->second.critical_current || !model->second.capacitance ||
        !model->second.resistance) {
        throw InputError(junction.name + ": *Bc needs icrit, cap and r0 in .model " + junction.model);
    }
    const double critical_current = *model->second.critical_current * area;
    const double capacitance = *model->second.capacitance * area;
    const double junction_resistance = *model->second.resistance / area;
    // Bc = 2 pi Ic R^2 C / Phi0。R は接合抵抗とシャント抵抗の並列
    const double total = std::sqrt(shunt.parameter * flux_quantum / (2 * pi * critical_current * capacitance));
    // 接合抵抗だけで目標より減衰が強い場合は、シャントなしに最も近い値にする
    const double ohms = total < junction_resistance ? total * junction_resistance / (junction_resistance - total) : 1e6;
    return ohms / si_multiplier(shunt.unit);
}

std::vector<std::string> render(const Circuit& circuit, const Values& values) {
    std::vector<std::string> lines = circuit.lines;
    for (ElementId i = 0; i < values.size(); i++) {
        const Element& e = circuit.elements[i];
        if (values[i] == e.nominal) continue;
        std::vector<TextSpan> spans = e.value_at;
        replace_spans(lines, spans, format_value(values[i]));
    }
    return lines;
}

Circuit apply_values(const Circuit& circuit, const Values& values) {
    Circuit result = circuit;
    for (ElementId i = 0; i < values.size(); i++) {
        Element& e = result.elements[i];
        if (values[i] == e.nominal) continue;
        e.nominal = values[i];
        replace_spans(result.lines, e.value_at, format_value(values[i]));
        if (e.shunt) {
            e.shunt->resistance = shunt_resistance(result, e, e.nominal);
            std::vector<TextSpan> span{e.shunt->at};
            replace_spans(result.lines, span, format_value(e.shunt->resistance));
            e.shunt->at = span.front();
        }
    }
    return result;
}

}
