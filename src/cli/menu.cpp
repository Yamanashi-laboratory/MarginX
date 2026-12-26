#include "marginx/adapters/config.hpp"
#include "marginx/cli/options.hpp"
#include "marginx/core/errors.hpp"

#include <istream>
#include <ostream>
#include <string>

namespace marginx {
namespace {

template <class T>
T ask(std::istream& in, std::ostream& out, const std::string& prompt) {
    out << prompt << std::flush;
    T value{};
    if (!(in >> value)) throw UsageError("please input a correct value");
    out << '\n';
    return value;
}

ScoreWeights ask_score(std::istream& in, std::ostream& out) {
    out << " Select the Kind of Score\n"
           " 1: Only Critical Margin\n"
           " 2: Only Bias Margin\n"
           " 3: Only upper critical Margin\n"
           " 4: Only lower critical Margin\n"
           " 5: Sum of Critical Margin and Bias Margin\n"
           " 6: Sum of Critical Margin and Bias Margin * 2\n"
           " 7: Others ( input yourself )\n\n";
    switch (ask<int>(in, out, "  Selected Score : ")) {
        case 1: return {1, 0, 0, 0};
        case 2: return {0, 1, 0, 0};
        case 3: return {0, 0, 1, 0};
        case 4: return {0, 0, 0, 1};
        case 5: return {1, 1, 0, 0};
        case 6: return {1, 2, 0, 0};
        case 7: {
            ScoreWeights w;
            w.critical = ask<double>(in, out, " Critical Margin Power : ");
            w.bias = ask<double>(in, out, " Bias Margin Power : ");
            w.upper = ask<double>(in, out, " Upper Critical Margin Power : ");
            w.lower = ask<double>(in, out, " Lower Critical Margin Power : ");
            return w;
        }
        default: throw UsageError("please input a correct number");
    }
}

}

bool run_menu(std::istream& in, std::ostream& out, Options& options) {
    const bool jsim = options.simulator == "jsim";
    if (jsim) out << " This is JSIM mode.\n";
    out << " Please select an operation mode.\n\n"
           " 1. Judge operation\n"
           " 2. Calculate Margin (accurately)\n"
           " 3. Calculate Margin (binary search)\n"
           " 4. Calculate Margin (accurately, with synchro)\n"
           " 5. Optimization with Critical Margin Method\n"
           " 6. Optimization with Center of Gravity Method (CGM)\n"
           " 7. Sequential Optimization with CGM\n";
    if (!jsim) out << " 8. JSIM modes\n";
    const int selected = ask<int>(in, out, "  Selected: ");
    switch (selected) {
        case 0:
            out << " Intermediary files are now removed automatically.\n";
            return false;
        case 1:
            options.command = Command::Check;
            return true;
        case 2:
        case 3:
        case 4:
            options.command = Command::Margin;
            options.margin_method = selected == 3 ? MarginMethod::Bisect : MarginMethod::Step;
            options.sync = selected == 4;
            return true;
        case 5:
            options.command = Command::Optimize;
            options.optimize_method = OptimizeMethod::Cmm;
            return true;
        case 6:
        case 7:
            options.command = Command::Optimize;
            options.optimize_method = OptimizeMethod::Cgm;
            options.weights = ask_score(in, out);
            if (selected == 7) options.jobs = 1;
            return true;
        case 8:
            if (!jsim) {
                options.simulator = "jsim";
                return run_menu(in, out, options);
            }
            [[fallthrough]];
        default: throw UsageError("please input a correct number");
    }
}

void run_setup(std::istream& in, std::ostream& out) {
    out << " Please select a setting you want to setup.\n\n"
           " 1. setting JoSIM command (default command is \"josim\")\n"
           " 2. setting JSIM command (default command is \"jsim\")\n";
    const int selected = ask<int>(in, out, "  Selected Mode : ");
    if (selected != 1 && selected != 2) throw UsageError("please input a correct number");
    out << " Command or path : " << std::flush;
    std::string command;
    std::getline(in >> std::ws, command);
    if (command.empty()) throw UsageError("the command is empty");
    Config config = load_config();
    config[selected == 1 ? "josim" : "jsim"] = command;
    save_config(config);
    out << "\n Saved to " << config_path().string() << '\n';
}

}
