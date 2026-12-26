#include "marginx/adapters/simulators.hpp"

#include "marginx/adapters/netlist.hpp"
#include "marginx/support/process.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace marginx {
namespace {

namespace fs = std::filesystem;

std::string last_output(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream buffer;
    buffer << in.rdbuf();
    std::string text = buffer.str();
    text.erase(text.find_last_not_of(" \t\r\n") + 1);
    if (text.size() > 600) text = "..." + text.substr(text.size() - 600);
    return text.empty() ? "" : "\n" + text;
}

SimulationResult simulate(const std::string& command, double timeout_seconds, std::vector<std::string> lines,
                          bool run_in_temp, bool has_header) {
    const auto executable = find_executable(command);
    if (!executable) return SimulationFailure{FailureKind::NotFound, "can't find the simulator '" + command + "'"};

    const TempDir directory;
    const fs::path log = directory.path() / "log.txt", csv = directory.path() / "out.csv";
    fs::path input = directory.path() / "in.cir";
    for (std::string& line : lines) {
        if (is_file_directive(line)) line = ".FILE " + (run_in_temp ? csv.filename() : csv).string();
    }
    {
        std::ofstream out(input, std::ios::binary);
        write_lines(out, lines, true);
        out.close();
        if (!out) return SimulationFailure{FailureKind::BadOutput, "can't write " + input.string()};
    }

    ProcessOptions options;
    options.arguments = {*executable, (run_in_temp ? input.filename() : input).string()};
    options.output = log;
    if (run_in_temp) options.directory = directory.path();
    options.timeout_seconds = timeout_seconds;
    const ProcessResult result = run_process(options);
    if (result.timed_out) {
        return SimulationFailure{FailureKind::TimedOut, command + " did not finish within the time limit"};
    }
    if (result.exit_code != 0) {
        return SimulationFailure{FailureKind::Exited, command + " failed with exit code " +
                                                          std::to_string(result.exit_code) + last_output(log)};
    }
    std::ifstream in(csv);
    if (!in) return SimulationFailure{FailureKind::BadOutput, command + " wrote no result" + last_output(log)};
    SimulationResult waves = parse_waveforms(in, has_header);
    if (auto* failure = std::get_if<SimulationFailure>(&waves)) {
        failure->detail = command + ": " + failure->detail + last_output(log);
    }
    return waves;
}

}

SimulationResult parse_waveforms(std::istream& in, bool has_header) {
    const auto bad = [](const std::string& why) { return SimulationFailure{FailureKind::BadOutput, why}; };
    std::string line;
    if (has_header && !std::getline(in, line)) return bad("the result is empty");
    Waveforms waves;
    while (std::getline(in, line)) {
        std::replace(line.begin(), line.end(), ',', ' ');
        std::vector<double> row;
        const char* p = line.c_str();
        for (char* end = nullptr;; p = end) {
            const double value = std::strtod(p, &end);
            if (end == p) break;
            row.push_back(value);
        }
        while (std::isspace(static_cast<unsigned char>(*p))) p++;
        if (*p != '\0') return bad("can't read the result: " + line);
        if (row.empty()) continue;
        if (waves.time_ps.empty()) waves.phase.resize(row.size() - 1);
        if (row.size() != waves.phase.size() + 1) return bad("the result has rows of different length");
        waves.time_ps.push_back(row[0] * 1e12);
        for (std::size_t i = 1; i < row.size(); i++) waves.phase[i - 1].push_back(row[i]);
    }
    if (waves.time_ps.size() < 2 || waves.phase.empty()) return bad("the result has no waveform");
    if (!(waves.time_ps[1] > waves.time_ps[0])) return bad("the time in the result does not increase");
    return waves;
}

std::string jsim_print(const std::string& line) {
    std::istringstream in(line);
    std::string command, mode, name;
    in >> command >> mode >> name;
    std::transform(command.begin(), command.end(), command.begin(), [](unsigned char c) { return std::tolower(c); });
    const std::size_t dot = name.rfind('.');
    if (command != ".print" || dot == std::string::npos) return line;
    return ".print " + mode + " " + name.substr(dot + 1) + "_" + name.substr(0, dot);
}

JosimSimulator::JosimSimulator(std::string command, double timeout_seconds)
    : command_(std::move(command)), timeout_seconds_(timeout_seconds) {}

SimulationResult JosimSimulator::run(const Circuit& circuit, const Values& values) const {
    // .include の相対パスが使えるように、現在のフォルダのまま実行する
    return simulate(command_, timeout_seconds_, render(circuit, values), false, true);
}

JsimSimulator::JsimSimulator(std::string command, double timeout_seconds)
    : command_(std::move(command)), timeout_seconds_(timeout_seconds) {}

SimulationResult JsimSimulator::run(const Circuit& circuit, const Values& values) const {
    std::vector<std::string> lines = render(circuit, values);
    for (std::string& line : lines) line = jsim_print(line);
    return simulate(command_, timeout_seconds_, std::move(lines), true, false);
}

}
