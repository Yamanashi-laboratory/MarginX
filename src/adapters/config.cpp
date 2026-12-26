#include "marginx/adapters/config.hpp"

#include "marginx/core/errors.hpp"

#include <cstdlib>
#include <fstream>

namespace marginx {
namespace {

std::string trim(const std::string& s) {
    const std::size_t begin = s.find_first_not_of(" \t\r");
    return begin == std::string::npos ? "" : s.substr(begin, s.find_last_not_of(" \t\r") - begin + 1);
}

std::string environment(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

}

Config parse_config(std::istream& in) {
    Config config;
    for (std::string line; std::getline(in, line);) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        const std::size_t equal = line.find('=');
        if (equal == std::string::npos) throw InputError("config: 'key = value' is expected: " + line);
        const std::string key = trim(line.substr(0, equal));
        if (key != "josim" && key != "jsim") throw InputError("config: unknown key '" + key + "'");
        config[key] = trim(line.substr(equal + 1));
    }
    return config;
}

std::filesystem::path config_path() {
    std::filesystem::path base = environment("XDG_CONFIG_HOME");
    if (base.empty()) {
        const std::string home = environment("HOME");
        if (home.empty()) throw InputError("config: HOME is not set");
        base = std::filesystem::path(home) / ".config";
    }
    return base / "marginx" / "config";
}

Config load_config() {
    if (environment("XDG_CONFIG_HOME").empty() && environment("HOME").empty()) return {};
    std::ifstream in(config_path());
    return in ? parse_config(in) : Config{};
}

void save_config(const Config& config) {
    const std::filesystem::path path = config_path();
    std::error_code ignored;
    std::filesystem::create_directories(path.parent_path(), ignored);
    std::ofstream out(path);
    for (const auto& [key, value] : config) out << key << " = " << value << '\n';
    out.close();
    if (!out) throw InputError("can't write " + path.string());
}

std::string simulator_command(const Config& config, const std::string& simulator) {
    const std::string value = environment(simulator == "jsim" ? "MARGINX_JSIM" : "MARGINX_JOSIM");
    if (!value.empty()) return value;
    const auto found = config.find(simulator);
    return found != config.end() && !found->second.empty() ? found->second : simulator;
}

}
