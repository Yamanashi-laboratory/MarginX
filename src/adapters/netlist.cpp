#include "marginx/adapters/netlist.hpp"

#include "marginx/core/errors.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace marginx {
namespace {

namespace fs = std::filesystem;

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
    return s;
}

std::string upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::toupper(c); });
    return s;
}

bool starts_with(const std::string& s, const char* prefix) { return s.rfind(prefix, 0) == 0; }

struct Token {
    std::string text;
    std::size_t offset;
};

std::vector<Token> tokenize(const std::string& line, const char* separators, std::size_t begin = 0,
                            std::size_t end = std::string::npos) {
    std::vector<Token> tokens;
    end = std::min(end, line.size());
    while (true) {
        begin = line.find_first_not_of(separators, begin);
        if (begin >= end) return tokens;
        const std::size_t stop = std::min(line.find_first_of(separators, begin), end);
        tokens.push_back({line.substr(begin, stop - begin), begin});
        begin = stop;
    }
}
constexpr const char* blanks = " \t\r";

struct Number {
    double value;
    std::string suffix;
    std::size_t length; // 数字部分の長さ
};

std::optional<Number> parse_number(const std::string& text) {
    const std::size_t digit = text.find_first_not_of("+-.");
    if (digit == std::string::npos || !std::isdigit(static_cast<unsigned char>(text[digit]))) return std::nullopt;
    char* end = nullptr;
    const double value = std::strtod(text.c_str(), &end);
    const std::size_t length = static_cast<std::size_t>(end - text.c_str());
    if (length == 0 || !std::isfinite(value)) return std::nullopt;
    return Number{value, text.substr(length), length};
}

// "key = value" の value を探す
std::optional<Token> find_assignment(const std::string& line, const std::string& key) {
    const std::string text = lower(line);
    for (std::size_t at = text.find(key); at != std::string::npos; at = text.find(key, at + 1)) {
        if (at > 0 && std::isalnum(static_cast<unsigned char>(text[at - 1]))) continue;
        std::size_t p = text.find_first_not_of(blanks, at + key.size());
        if (p == std::string::npos || text[p] != '=') continue;
        p = text.find_first_not_of(blanks, p + 1);
        if (p == std::string::npos) return std::nullopt;
        const std::size_t end = std::min(text.find_first_of(" \t\r,)", p), text.size());
        return Token{line.substr(p, end - p), p};
    }
    return std::nullopt;
}

struct Range {
    std::optional<double> min, max;
    bool min_given = false, max_given = false;
};

class CircuitParser {
public:
    Circuit parse(std::istream& in) {
        std::stringstream buffer;
        buffer << in.rdbuf();
        const std::string text = buffer.str();
        circuit_.ends_with_newline = !text.empty() && text.back() == '\n';
        for (std::string line; std::getline(buffer, line);) circuit_.lines.push_back(line);

        bool has_file = false;
        for (number_ = 0; number_ < circuit_.lines.size(); number_++) {
            const std::string& line = circuit_.lines[number_];
            has_file = has_file || is_file_directive(line);
            if (starts_with(line, "*")) {
                directive(line);
            } else if (starts_with(lower(line), ".model")) {
                model();
            } else if (starts_with(lower(line), ".print")) {
                print(line);
            } else if (!line.empty()) {
                element(line);
            }
        }
        if (!has_file) throw InputError("the circuit file needs a .FILE line");
        if (circuit_.elements.empty()) {
            throw InputError("no target element (names of target elements start with a lowercase letter)");
        }
        finish();
        return std::move(circuit_);
    }

private:
    Circuit circuit_;
    std::array<Range, element_kind_count> ranges_{{
        {0, 1000}, {-1, 1}, {0.1, 3}, {0, 3}, {0, 3}, {0, 1000}, {}, {}, // L K B BI C R V I
    }};
    std::size_t number_ = 0;

    [[noreturn]] void fail(const std::string& message) const {
        throw InputError("circuit file line " + std::to_string(number_ + 1) + ": " + message);
    }
    void warn(const std::string& message) { circuit_.warnings.push_back(message); }

    double assigned_number(const std::string& line) const {
        const std::size_t equal = line.find('=');
        const std::vector<Token> tokens =
            equal == std::string::npos ? std::vector<Token>{} : tokenize(line, blanks, equal + 1);
        const auto number = tokens.empty() ? std::nullopt : parse_number(tokens[0].text);
        if (!number) fail("a number is expected after '='");
        return number->value;
    }

    Element& last_element() {
        if (circuit_.elements.empty()) fail("there is no target element before this line");
        return circuit_.elements.back();
    }

    void directive(const std::string& line) {
        static const std::array<const char*, element_kind_count> names{"L", "K", "B", "BI", "C", "R", "V", "I"};
        for (std::size_t k = 0; k < names.size(); k++) {
            const std::string prefix = std::string("*") + names[k];
            if (starts_with(line, (prefix + "MIN").c_str())) {
                ranges_[k].min = assigned_number(line);
                ranges_[k].min_given = true;
                return;
            }
            if (starts_with(line, (prefix + "MAX").c_str())) {
                ranges_[k].max = assigned_number(line);
                ranges_[k].max_given = true;
                return;
            }
        }
        if (starts_with(line, "*MIN")) {
            last_element().min = assigned_number(line);
        } else if (starts_with(line, "*MAX")) {
            last_element().max = assigned_number(line);
        } else if (starts_with(line, "*FIX")) {
            last_element().fixed = true;
        } else if (starts_with(line, "*SYN")) {
            last_element().sync_group = static_cast<int>(assigned_number(line));
        }
    }

    void model() {
        std::string text = circuit_.lines[number_];
        for (std::size_t i = number_ + 1; i < circuit_.lines.size() && starts_with(circuit_.lines[i], "+"); i++) {
            text += " " + circuit_.lines[i].substr(1);
        }
        const std::vector<Token> tokens = tokenize(text, " \t\r(");
        if (tokens.size() < 3 || lower(tokens[2].text) != "jj") return;
        const auto read = [&](const char* key) -> std::optional<double> {
            const auto token = find_assignment(text, key);
            const auto number = token ? parse_number(token->text) : std::nullopt;
            if (!number) return std::nullopt;
            return number->value * si_multiplier(number->suffix);
        };
        circuit_.models[lower(tokens[1].text)] = {read("icrit"), read("cap"), read("r0")};
    }

    void print(const std::string& line) {
        const std::vector<Token> tokens = tokenize(line, blanks);
        for (std::size_t i = 1; i + 1 < tokens.size(); i++) {
            if (lower(tokens[i].text) == "phase") circuit_.probes.push_back(tokens[++i].text);
        }
    }

    std::optional<ElementKind> kind_of(const std::string& line) const {
        switch (line[0]) {
            case 'l': return ElementKind::Inductor;
            case 'k': return ElementKind::Coupling;
            case 'b':
                return line.size() > 1 && (line[1] == 'i' || line[1] == 'I') ? ElementKind::BiasJunction
                                                                             : ElementKind::Junction;
            case 'c': return ElementKind::Capacitor;
            case 'r': return ElementKind::Resistor;
            case 'v': return ElementKind::VoltageSource;
            case 'i': return ElementKind::CurrentSource;
            default: return std::nullopt;
        }
    }

    void element(const std::string& line) {
        const auto kind = kind_of(line);
        if (!kind) return;
        const std::vector<Token> tokens = tokenize(line, blanks);
        if (tokens.size() < 4) fail("incomplete element: " + line);

        Element e;
        e.name = upper(tokens[0].text);
        e.kind = *kind;
        if (*kind == ElementKind::Junction || *kind == ElementKind::BiasJunction) {
            const auto area = find_assignment(line, "area");
            if (!area) fail(e.name + ": area= is missing");
            e.model = lower(tokens[3].text);
            set_value(e, *area);
            if (*kind == ElementKind::Junction) e.shunt = read_shunt(tokens);
        } else if (is_bias(*kind)) {
            read_source(e, line, tokens);
        } else {
            set_value(e, tokens[3]);
        }
        circuit_.elements.push_back(std::move(e));
        apply_range(circuit_.elements.back());
        add_shunt_as_element();
    }

    void set_value(Element& e, const Token& token) const {
        const auto number = parse_number(token.text);
        if (!number) fail(e.name + ": can't read the value '" + token.text + "'");
        e.nominal = number->value;
        e.unit = number->suffix;
        e.value_at.push_back({number_, token.offset, number->length});
    }

    void read_source(Element& e, const std::string& line, const std::vector<Token>& tokens) const {
        const std::string text = lower(line);
        const std::size_t pwl = text.find("pwl", tokens[2].offset);
        if (pwl == std::string::npos) { // "ib 0 1 280uA" または "ib 0 1 dc 280uA"
            const bool dc = lower(tokens[3].text) == "dc";
            if (tokens.size() != (dc ? 5u : 4u)) fail(e.name + ": only DC and PWL sources can be targets");
            set_value(e, tokens[dc ? 4 : 3]);
            return;
        }
        const std::size_t open = text.find('(', pwl), close = text.find(')', pwl);
        if (open == std::string::npos || close == std::string::npos) fail(e.name + ": pwl( ... ) is expected");
        const std::vector<Token> points = tokenize(line, " \t\r,", open + 1, close);
        if (points.size() < 2 || points.size() % 2 != 0) fail(e.name + ": pwl needs pairs of time and value");
        for (std::size_t i = 1; i < points.size(); i += 2) {
            const auto number = parse_number(points[i].text);
            if (!number) fail(e.name + ": can't read the value '" + points[i].text + "'");
            if (number->value == 0) continue;
            if (!e.value_at.empty() && (number->value != e.nominal || lower(number->suffix) != lower(e.unit))) {
                fail(e.name + ": a pwl target must have a single nonzero level (use an uppercase name to exclude it)");
            }
            set_value(e, points[i]);
        }
        if (e.value_at.empty()) fail(e.name + ": pwl has no nonzero level");
    }

    // JJ の次の行が RS で始まり、*Bc= か *SHUNT= があればシャント抵抗とみなす
    std::optional<Shunt> read_shunt(const std::vector<Token>& junction) {
        if (number_ + 1 >= circuit_.lines.size()) return std::nullopt;
        const std::string& line = circuit_.lines[number_ + 1];
        if (!starts_with(line, "RS") && !starts_with(line, "Rs")) return std::nullopt;
        const auto bc = find_assignment(line, "*bc"), product = find_assignment(line, "*shunt");
        if (!bc && !product) return std::nullopt;
        const std::vector<Token> tokens = tokenize(line, blanks);
        const auto parameter = parse_number((bc ? *bc : *product).text);
        const auto resistance = tokens.size() > 3 ? parse_number(tokens[3].text) : std::nullopt;
        number_++;
        if (!parameter || !resistance) fail("can't read the shunt resistor");
        const Shunt shunt{bc ? ShuntRule::StewartMcCumber : ShuntRule::ConstantProduct, parameter->value,
                          resistance->value, resistance->suffix, {number_, tokens[3].offset, resistance->length}};
        const bool same = tokens[1].text == junction[1].text && tokens[2].text == junction[2].text;
        const bool swapped = tokens[1].text == junction[2].text && tokens[2].text == junction[1].text;
        if (!same && !swapped) {
            warn(tokens[0].text + " is not connected in parallel with " + junction[0].text + " (nodes " +
                 tokens[1].text + " " + tokens[2].text + " and " + junction[1].text + " " + junction[2].text + ")");
        }
        number_--;
        return shunt;
    }

    // *calc: シャント抵抗そのものを対象にする
    void add_shunt_as_element() {
        if (circuit_.elements.back().kind != ElementKind::Junction || number_ + 1 >= circuit_.lines.size()) return;
        const std::string line = circuit_.lines[number_ + 1];
        if (!starts_with(line, "RS") && !starts_with(line, "Rs")) return;
        if (lower(line).find("*calc") == std::string::npos) return;
        const std::vector<Token> tokens = tokenize(line, blanks);
        number_++;
        if (tokens.size() < 4) fail("incomplete element: " + line);
        Element e;
        e.name = upper(tokens[0].text);
        e.kind = ElementKind::Resistor;
        set_value(e, tokens[3]);
        circuit_.elements.push_back(std::move(e));
        apply_range(circuit_.elements.back());
    }

    void apply_range(Element& e) {
        const Range& range = ranges_[static_cast<std::size_t>(e.kind)];
        const bool below = range.min && e.nominal < *range.min, above = range.max && e.nominal > *range.max;
        // 既定の範囲は単位を考慮していないので、元の値が外れるなら使わない
        if (!below || range.min_given) e.min = range.min;
        if (!above || range.max_given) e.max = range.max;
        if ((below && !range.min_given) || (above && !range.max_given)) {
            warn(e.name + ": the default range does not include the original value, so it is not applied");
        }
    }

    void finish() {
        for (const Element& e : circuit_.elements) {
            if (e.min && e.max && *e.min > *e.max) throw InputError(e.name + ": MIN is larger than MAX");
            if (!e.shunt) continue;
            try {
                const double computed = shunt_resistance(circuit_, e, e.nominal);
                if (std::abs(computed - e.shunt->resistance) > 0.01 * std::abs(e.shunt->resistance)) {
                    warn(e.name + ": the shunt resistor is " + format_value(e.shunt->resistance) + e.shunt->unit +
                         " in the file but its *Bc / *SHUNT gives " + format_value(std::round(computed * 1000) / 1000) +
                         e.shunt->unit + " (used when the optimizer changes the area)");
                }
            } catch (const InputError& error) {
                warn(error.what());
            }
        }
        std::stable_sort(circuit_.elements.begin(), circuit_.elements.end(),
                         [](const Element& a, const Element& b) { return a.kind < b.kind; });
    }
};

template <class Parse>
auto load(const fs::path& path, Parse parse) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw InputError("can't open " + path.string());
    try {
        return parse(in);
    } catch (const InputError& e) {
        throw InputError(path.string() + ": " + e.what());
    }
}

}

bool is_file_directive(const std::string& line) {
    const std::vector<Token> tokens = tokenize(line, blanks);
    return !tokens.empty() && lower(tokens[0].text) == ".file";
}

Circuit parse_circuit(std::istream& in) { return CircuitParser().parse(in); }

void write_lines(std::ostream& out, const std::vector<std::string>& lines, bool ends_with_newline) {
    for (std::size_t i = 0; i < lines.size(); i++) {
        out << lines[i];
        if (i + 1 < lines.size() || ends_with_newline) out << '\n';
    }
}

JudgementSpec parse_judgement(std::istream& in) {
    JudgementSpec spec;
    std::size_t number = 0;
    for (std::string line; std::getline(in, line);) {
        number++;
        const std::vector<Token> tokens = tokenize(line, blanks);
        if (tokens.empty() || tokens[0].text[0] == '*' || tokens[0].text[0] == '#') continue;
        const std::string where = "line " + std::to_string(number) + ": ";
        if (!parse_number(tokens[0].text)) {
            if (std::any_of(tokens[0].text.begin(), tokens[0].text.end(),
                            [](unsigned char c) { return std::isalpha(c); })) {
                spec.push_back({tokens[0].text, {}});
            }
            continue;
        }
        if (spec.empty()) throw InputError(where + "an element name is expected before the first window");
        std::vector<double> values;
        for (const Token& token : tokens) {
            const auto value = parse_number(token.text);
            if (!value || !value->suffix.empty()) break;
            values.push_back(value->value);
        }
        if (values.size() < 3) throw InputError(where + "'begin end phase' is expected");
        if (values[0] >= values[1]) throw InputError(where + "the window must end after it begins");
        spec.back().windows.push_back({values[0], values[1], values[2], values.size() > 3 && values[3] == 1});
    }
    if (std::none_of(spec.begin(), spec.end(), [](const ProbeRule& r) { return !r.windows.empty(); })) {
        throw InputError("the judgement file has no window");
    }
    return spec;
}

fs::path find_circuit(const std::string& name) {
    const std::string extension = fs::path(name).extension().string();
    if ((extension == ".cir" || extension == ".inp") && fs::is_regular_file(name)) return name;
    for (const char* candidate : {".cir", ".inp"}) {
        if (fs::is_regular_file(name + candidate)) return name + candidate;
    }
    throw InputError("can't find " + name + ".cir or " + name + ".inp");
}

Circuit load_circuit(const fs::path& path) {
    return load(path, [](std::istream& in) { return parse_circuit(in); });
}

JudgementSpec load_judgement(const fs::path& path) {
    return load(path, [](std::istream& in) { return parse_judgement(in); });
}

void save_circuit(const fs::path& path, const Circuit& circuit) {
    std::ofstream out(path, std::ios::binary);
    write_lines(out, circuit.lines, circuit.ends_with_newline);
    out.close();
    if (!out) throw InputError("can't write " + path.string());
}

std::vector<std::string> check_probes(const Circuit& circuit, const JudgementSpec& spec) {
    std::vector<std::string> warnings;
    if (circuit.probes.size() != spec.size()) return warnings; // 数の違いは判定時にエラーになる
    for (std::size_t i = 0; i < spec.size(); i++) {
        const std::string probe = upper(circuit.probes[i]), name = upper(spec[i].name);
        if (probe != name && !starts_with(probe, (name + ".").c_str())) {
            warnings.push_back("judgement '" + spec[i].name + "' is applied to .print '" + circuit.probes[i] +
                               "' because they are matched by order");
        }
    }
    return warnings;
}

}
