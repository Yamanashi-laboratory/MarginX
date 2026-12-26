#include "marginx/adapters/report.hpp"

#include "marginx/core/errors.hpp"
#include "marginx/support/process.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace marginx {
namespace {

// 結果では JJ を J で始まる名前にする
std::string label(const Element& e) {
    const bool junction = e.kind == ElementKind::Junction || e.kind == ElementKind::BiasJunction;
    return junction ? "J" + e.name.substr(1) : e.name;
}

// "2p" と書かれたインダクタンスは "pH" と表示する
std::string display_unit(const Element& e) {
    std::string base;
    switch (e.kind) {
        case ElementKind::Inductor: base = "H"; break;
        case ElementKind::Capacitor: base = "F"; break;
        case ElementKind::Resistor: base = "ohm"; break;
        case ElementKind::VoltageSource: base = "V"; break;
        case ElementKind::CurrentSource: base = "A"; break;
        default: return "";
    }
    const std::string prefixes = "fpnumkxgtFPNUMKXGT";
    const bool prefix_only = e.unit.empty() || e.unit == "meg" || e.unit == "MEG" || e.unit == "Meg" ||
                             (e.unit.size() == 1 && prefixes.find(e.unit) != std::string::npos);
    return prefix_only ? e.unit + base : e.unit;
}

}

void print_chart(std::ostream& stream, const Circuit& circuit, const Margins& margins) {
    std::ostringstream out;
    const std::string scale = "                  -50%                                                 50%\n";
    const std::string border = "                    +---------------------------------------------------+\n";
    out << '\n' << scale << border << std::fixed << std::setprecision(2);
    for (ElementId i = 0; i < margins.size(); i++) {
        const double lower = std::min(-margins[i].lower.percent, 50.0), upper = std::min(margins[i].upper.percent, 50.0);
        const auto bar = [](double p) { return std::string(static_cast<std::size_t>(std::ceil(std::max(p, 0.0) / 2)), '#'); };
        out << std::right << std::setw(6) << circuit.elements[i].name << "  :  " << std::setw(6) << -lower << " % ["
            << std::setw(25) << bar(lower) << '|' << std::left << std::setw(25) << bar(upper) << ']' << std::right
            << std::setw(6) << upper << " %\n";
    }
    out << border << scale;
    for (const bool bias : {false, true}) {
        if (const auto id = critical_element(circuit, margins, bias)) {
            out << (bias ? "    Bias Margin     : " : "    Critical Margin : ") << margins[*id].smaller_side() << " % ('"
                << circuit.elements[*id].name << "')\n";
        }
    }
    stream << out.str() << '\n';
}

void print_details(std::ostream& stream, const Circuit& circuit, const Margins& margins) {
    std::ostringstream out;
    out << std::fixed;
    for (ElementId i = 0; i < margins.size(); i++) {
        const Element& e = circuit.elements[i];
        const Margin& m = margins[i];
        out << std::setprecision(3) << std::right << std::setw(6) << label(e) << " : " << std::setw(8) << e.nominal << ' '
            << std::left << std::setw(5) << display_unit(e) << " Lower: " << std::setw(8) << m.lower.value
            << " Upper: " << std::setw(8) << m.upper.value << " Median: " << std::setw(8)
            << (m.lower.value + m.upper.value) / 2 << std::setprecision(2) << std::right << std::setw(9)
            << m.lower.percent << " % ~ " << std::setw(7) << m.upper.percent << " %";
        if (m.lower.reached_search_limit || m.upper.reached_search_limit) {
            out << "  (search limit:" << (m.lower.reached_search_limit ? " lower" : "")
                << (m.upper.reached_search_limit ? " upper" : "") << ')';
        }
        out << '\n';
    }
    stream << out.str();
}

void write_results(const std::string& name, const Circuit& circuit, const Margins& margins, const std::string& note) {
    std::ostringstream csv;
    for (ElementId i = 0; i < margins.size(); i++) {
        csv << std::setw(5) << label(circuit.elements[i]) << ',' << std::setprecision(4) << std::setw(6)
            << margins[i].lower.percent << ',' << std::setw(6) << margins[i].upper.percent << '\n';
    }
    std::ostringstream text;
    print_details(text, circuit, margins);
    text << note;

    const auto write = [](const std::string& path, const std::string& content) {
        std::ofstream out(path);
        out << content;
        out.close();
        if (!out) throw InputError("can't write " + path);
    };
    write("result_" + name + ".csv", csv.str());
    write("result.csv", csv.str());
    write("result_" + name + ".txt", text.str());
}

bool show_figure(const std::filesystem::path& csv) {
    static const char* const script = R"PY(
import sys
import pandas as pd
import matplotlib.pyplot as plt

df = pd.read_csv(sys.argv[1], header=None, names=["Label", "Negative", "Positive"])
fig, ax = plt.subplots(figsize=(10, 8))
df.plot.barh(x="Label", y=["Negative", "Positive"], stacked=True, ax=ax, color="darkorange", legend=False, fontsize=15)
plt.xlabel("Margin [%]", fontsize=15)
plt.ylabel("")
plt.xlim(-50, 50)
plt.xticks(range(-50, 51, 10), fontsize=15)
ax.axvline(0, color="darkgrey", linewidth=1)
ax.invert_yaxis()
plt.show()
)PY";
    const auto python = find_executable("python3");
    if (!python) return false;
    ProcessOptions options;
    options.arguments = {*python, "-c", script, csv.string()};
    options.timeout_seconds = 24 * 3600; // ウィンドウが閉じられるまで待つ
    return run_process(options).exit_code == 0;
}

}
