#include "marginx/cli/options.hpp"

#include "marginx/core/errors.hpp"

#include <cctype>
#include <cmath>
#include <sstream>

namespace marginx {
namespace {

double to_number(const std::string& option, const std::string& text) {
    std::size_t used = 0;
    double value = 0;
    try {
        value = std::stod(text, &used);
    } catch (const std::exception&) {
        used = 0;
    }
    if (used == 0 || used != text.size() || !std::isfinite(value)) {
        throw UsageError(option + ": '" + text + "' is not a number");
    }
    return value;
}

std::uint64_t to_integer(const std::string& option, const std::string& text) {
    std::size_t used = 0;
    std::uint64_t value = 0;
    try {
        if (!text.empty() && std::isdigit(static_cast<unsigned char>(text[0]))) value = std::stoull(text, &used);
    } catch (const std::exception&) {
        used = 0;
    }
    if (used == 0 || used != text.size()) throw UsageError(option + ": '" + text + "' is not a valid integer");
    return value;
}

unsigned to_count(const std::string& option, const std::string& text) {
    const std::uint64_t value = to_integer(option, text);
    if (value == 0 || value > 1000000) throw UsageError(option + ": must be between 1 and 1000000");
    return static_cast<unsigned>(value);
}

}

ScoreWeights parse_score(const std::string& text) {
    ScoreWeights weights;
    weights.critical = 0;
    std::istringstream in(text);
    for (std::string item; std::getline(in, item, ',');) {
        const std::size_t equal = item.find('=');
        const std::string key = item.substr(0, equal);
        const double value = equal == std::string::npos ? 1 : to_number("--score", item.substr(equal + 1));
        if (key == "critical") weights.critical = value;
        else if (key == "bias") weights.bias = value;
        else if (key == "upper") weights.upper = value;
        else if (key == "lower") weights.lower = value;
        else throw UsageError("--score: use critical, bias, upper or lower (example: critical=1,bias=2)");
    }
    if (weights.critical == 0 && weights.bias == 0 && weights.upper == 0 && weights.lower == 0) {
        throw UsageError("--score: at least one weight must not be zero");
    }
    return weights;
}

Options parse_arguments(const std::vector<std::string>& arguments) {
    Options options;
    std::vector<std::string> words;
    std::string method;
    std::vector<std::string> optimize_only, margin_only;

    for (std::size_t i = 0; i < arguments.size(); i++) {
        std::string name = arguments[i];
        if (name.size() < 2 || name[0] != '-') {
            words.push_back(name);
            continue;
        }
        std::optional<std::string> attached;
        const std::size_t equal = name.find('=');
        if (name.rfind("--", 0) == 0 && equal != std::string::npos) {
            attached = name.substr(equal + 1);
            name.erase(equal);
        }
        const auto value = [&]() -> std::string {
            if (attached) return *attached;
            if (i + 1 >= arguments.size()) throw UsageError(name + " needs a value");
            return arguments[++i];
        };
        const auto flag = [&] {
            if (attached) throw UsageError(name + " does not take a value");
            return true;
        };

        if (name == "-h" || name == "--help") return Options{};
        if (name == "-s" || name == "--setup") {
            options.command = Command::Setup;
            return options;
        }
        if (name == "-d" || name == "--details") options.details = flag();
        else if (name == "-f" || name == "--figure") options.figure = flag();
        else if (name == "-j" || name == "--judge") options.judgement = value();
        else if (name == "-o" || name == "--output") options.output = value();
        else if (name == "--simulator") options.simulator = value();
        else if (name == "--simulator-command") options.simulator_command = value();
        else if (name == "--jobs") options.jobs = to_count(name, value());
        else if (name == "--timeout") options.timeout_seconds = to_number(name, value());
        else if (name == "--method") method = value();
        else if (name == "--sync") {
            options.sync = flag();
            margin_only.push_back(name);
        } else if (name == "--score") {
            options.weights = parse_score(value());
            optimize_only.push_back(name);
        } else if (name == "--seed") {
            options.seed = to_integer(name, value());
            optimize_only.push_back(name);
        } else if (name == "--iterations") {
            options.iterations = to_count(name, value());
            optimize_only.push_back(name);
        } else if (name == "--samples") {
            options.samples = to_count(name, value());
            optimize_only.push_back(name);
        } else if (name == "--cgm-failure-weight") {
            options.failure_weight = to_number(name, value());
            optimize_only.push_back(name);
        } else {
            throw UsageError("unknown option " + name);
        }
    }
    if (options.simulator != "josim" && options.simulator != "jsim") {
        throw UsageError("--simulator: use josim or jsim");
    }
    if (options.timeout_seconds <= 0 || options.timeout_seconds > 1e6) {
        throw UsageError("--timeout: must be between 0 and 1000000 seconds");
    }

    if (words.empty()) {
        if (!arguments.empty()) throw UsageError("the circuit file name is missing");
        return options;
    }
    options.command = Command::Menu;
    if (words[0] == "check") options.command = Command::Check;
    if (words[0] == "margin") options.command = Command::Margin;
    if (words[0] == "optimize") options.command = Command::Optimize;
    const std::size_t expected = options.command == Command::Menu ? 1 : 2;
    if (words.size() < expected) throw UsageError(words[0] + ": the circuit file name is missing");
    if (words.size() > expected) throw UsageError("unexpected argument '" + words[expected] + "'");
    options.circuit = words.back();

    if (options.command != Command::Margin && !margin_only.empty()) {
        throw UsageError(margin_only[0] + " is only for 'margin'");
    }
    // seed や score はメニューから最適化を選ぶ場合にも使える
    if ((options.command == Command::Check || options.command == Command::Margin) && !optimize_only.empty()) {
        throw UsageError(optimize_only[0] + " is only for 'optimize'");
    }
    if (!method.empty()) {
        if (options.command == Command::Margin && method == "bisect") options.margin_method = MarginMethod::Bisect;
        else if (options.command == Command::Margin && method == "step") options.margin_method = MarginMethod::Step;
        else if (options.command == Command::Optimize && method == "cmm") options.optimize_method = OptimizeMethod::Cmm;
        else if (options.command == Command::Optimize && method == "cgm") options.optimize_method = OptimizeMethod::Cgm;
        else throw UsageError("--method: use bisect or step for 'margin', cmm or cgm for 'optimize'");
    }
    return options;
}

}
