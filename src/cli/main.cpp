#include "marginx/adapters/config.hpp"
#include "marginx/adapters/netlist.hpp"
#include "marginx/adapters/report.hpp"
#include "marginx/adapters/simulators.hpp"
#include "marginx/app/analysis.hpp"
#include "marginx/cli/options.hpp"
#include "marginx/core/errors.hpp"
#include "marginx/support/process.hpp"

#include <algorithm>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <iostream>
#include <memory>
#include <random>
#include <thread>
#include <unistd.h>

using namespace marginx;

namespace {

enum ExitCode { Finished = 0, NotOperating = 1, WrongUsage = 2, WrongInput = 3, SimulatorFailed = 4, Interrupted = 130 };

void on_interrupt(int) { interrupted = true; }

std::string without_extension(const std::string& name) {
    const std::filesystem::path path(name);
    const std::string extension = path.extension().string();
    if (extension != ".cir" && extension != ".inp") return name;
    return std::filesystem::path(path).replace_extension().string();
}

int not_operating() {
    std::cerr << "The original circuit does not operate correctly, so nothing was calculated.\n"
                 "Run 'MarginX check' to see the violation.\n";
    return NotOperating;
}

int run_check(const Session& session, const Circuit& circuit) {
    const Verdict verdict = check(session, circuit, circuit.nominal());
    if (const auto* violation = std::get_if<Violation>(&verdict)) {
        const ProbeRule& rule = session.spec[violation->probe];
        const Window& window = rule.windows[violation->window];
        std::cout << "NOT PASSED\n A violation was detected in " << rule.name << " (element No. " << violation->probe + 1
                  << ") : " << window.begin_ps << " " << window.end_ps << " " << window.phase_pi << '\n';
        return NotOperating;
    }
    std::cout << "PASS\n";
    return Finished;
}

void report(const Options& options, const std::string& name, const Circuit& circuit, const Margins& margins,
            const std::string& note) {
    print_chart(std::cout, circuit, margins);
    if (options.details) print_details(std::cout, circuit, margins);
    write_results(name, circuit, margins, note);
    std::cout << " Result : result_" << name << ".txt, result_" << name << ".csv\n" << std::flush;
    if (options.figure && !show_figure("result_" + name + ".csv")) {
        std::cerr << "warning: can't show the figure (python3 with pandas and matplotlib is required)\n";
    }
}

int run_optimize(const Options& options, const Session& session, const Circuit& circuit,
                 const std::filesystem::path& input, const std::string& base, const std::string& name) {
    const std::string output = (options.output.empty() ? base + "_out" : options.output) + ".cir";
    std::error_code ignored;
    if (std::filesystem::equivalent(output, input, ignored)) throw UsageError("--output would overwrite the original circuit");
    std::string note;
    std::optional<Optimized> result;
    if (options.optimize_method == OptimizeMethod::Cmm) {
        result = optimize_cmm(session, circuit);
    } else {
        CgmOptions cgm;
        cgm.weights = options.weights;
        cgm.iterations = options.iterations;
        cgm.samples = options.samples;
        cgm.failure_weight = options.failure_weight;
        std::random_device random;
        cgm.seed = options.seed ? *options.seed : random();
        note = "# seed " + std::to_string(cgm.seed) + "\n";
        session.log("seed " + std::to_string(cgm.seed));
        result = optimize_cgm(session, circuit, cgm);
    }
    if (!result) return not_operating();

    save_circuit(output, result->circuit);
    report(options, name, result->circuit, result->margins, note);
    std::cout << " Output File : " << output << '\n';
    return Finished;
}

int run(const std::vector<std::string>& arguments) {
    Options options = parse_arguments(arguments);
    if (options.command == Command::Help) {
        print_help(std::cout);
        return Finished;
    }
    if (options.command == Command::Setup) {
        run_setup(std::cin, std::cout);
        return Finished;
    }

    const std::filesystem::path path = find_circuit(options.circuit);
    const std::string base = without_extension(options.circuit);
    const std::string name = std::filesystem::path(base).filename().string();
    const Circuit circuit = load_circuit(path);
    const JudgementSpec spec = load_judgement((options.judgement.empty() ? base : options.judgement) + ".txt");
    std::vector<std::string> warnings = circuit.warnings;
    for (const std::string& w : check_probes(circuit, spec)) warnings.push_back(w);
    for (const std::string& w : warnings) std::cerr << "warning: " << w << '\n';

    if (options.command == Command::Menu) {
        print_title(std::cerr);
        std::cerr << " Circuit File   : " << path.string() << "\n Sum of Target  : " << circuit.elements.size() << "\n\n";
        if (!run_menu(std::cin, std::cerr, options)) return Finished;
    }

    std::signal(SIGINT, on_interrupt);
    std::signal(SIGTERM, on_interrupt);

    std::string command = options.simulator_command;
    if (command.empty()) command = simulator_command(load_config(), options.simulator);
    std::unique_ptr<Simulator> simulator;
    if (options.simulator == "jsim") simulator = std::make_unique<JsimSimulator>(command, options.timeout_seconds);
    else simulator = std::make_unique<JosimSimulator>(command, options.timeout_seconds);

    Session session{*simulator, spec};
    session.jobs = options.jobs ? options.jobs : std::max(std::thread::hardware_concurrency(), 1u);
    session.log = [](const std::string& message) { std::cerr << message << '\n'; };
    if (options.command == Command::Margin && isatty(STDERR_FILENO)) {
        session.progress = [](std::size_t done, std::size_t total) {
            std::cerr << "\r Calculating Margins... " << done << " / " << total << (done == total ? "\n" : "") << std::flush;
        };
    }

    const auto start = std::chrono::steady_clock::now();
    int code = Finished;
    if (options.command == Command::Check) {
        code = run_check(session, circuit);
    } else if (options.command == Command::Margin) {
        const auto margins = measure_margins(session, circuit, options.margin_method, options.sync);
        if (margins) report(options, name, circuit, *margins, "");
        else code = not_operating();
    } else {
        code = run_optimize(options, session, circuit, path, base, name);
    }
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
    std::cerr << " RUN TIME : " << elapsed.count() << " s\n";
    return code;
}

}

int main(int argc, char* argv[]) {
    try {
        return run({argv + 1, argv + argc});
    } catch (const UsageError& e) {
        std::cerr << "ERROR : " << e.what() << "\nSee 'MarginX -h'.\n";
        return WrongUsage;
    } catch (const InputError& e) {
        std::cerr << "ERROR : " << e.what() << '\n';
        return WrongInput;
    } catch (const SimulationError& e) {
        std::cerr << "ERROR : " << e.what() << '\n';
        return SimulatorFailed;
    } catch (const Cancelled&) {
        std::cerr << "\nInterrupted.\n";
        return Interrupted;
    } catch (const std::exception& e) {
        std::cerr << "ERROR : " << e.what() << '\n';
        return SimulatorFailed;
    }
}
