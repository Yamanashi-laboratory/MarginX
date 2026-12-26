#include "marginx/adapters/config.hpp"
#include "marginx/adapters/netlist.hpp"
#include "marginx/adapters/simulators.hpp"
#include "marginx/core/errors.hpp"
#include "marginx/support/process.hpp"
#include "test.hpp"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>

using namespace marginx;
namespace fs = std::filesystem;

namespace {

const std::string model = ".model jmod jj(rtype=1, vg=2.8mV, cap=0.07pF, r0=160, rN=16, icrit=0.1mA)\n";

Circuit parse(const std::string& text) {
    std::istringstream in(text + "\n.FILE a.csv\n");
    return parse_circuit(in);
}

std::string text_of(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

fs::path script(const TempDir& directory, const std::string& body) {
    const fs::path path = directory.path() / "fake";
    std::ofstream(path) << "#!/bin/sh\nout=$(sed -n 's/^\\.FILE //p' \"$1\")\n" << body << '\n';
    fs::permissions(path, fs::perms::owner_all);
    return path;
}

FailureKind failure_of(const SimulationResult& r) { return std::get<SimulationFailure>(r).kind; }

}

TEST(adapters, circuit_round_trip_is_exact) {
    const std::string source = std::string(MARGINX_SOURCE_DIR) + "/test_circuits/test_JTL.cir";
    const Circuit c = load_circuit(source);
    std::ostringstream out;
    write_lines(out, apply_values(c, c.nominal()).lines, c.ends_with_newline);
    CHECK(out.str() == text_of(source));
    CHECK(c.elements.size() == 5);
    CHECK(c.elements[4].name == "IB01" && c.elements[4].fixed && !c.elements[4].max);
    CHECK((c.probes == std::vector<std::string>{"b01", "b02"}));
}

TEST(adapters, only_the_value_is_replaced) {
    const Circuit c = parse("l1 1 2  2.425p  comment\r\nrout 5 0 1meg\nib 0 1 pwl(0ps 0uA 5ps 280uA 90ps 280uA)\nc1 5 0 0.1p");
    CHECK(c.elements.size() == 4);
    CHECK(c.elements[1].kind == ElementKind::Capacitor);
    Values v = c.nominal();
    v = {2.5, 0.12345, 2, 300.5};
    const auto lines = render(c, v);
    CHECK(lines[0] == "l1 1 2  2.5p  comment\r");
    CHECK(lines[1] == "rout 5 0 2meg");
    CHECK(lines[2] == "ib 0 1 pwl(0ps 0uA 5ps 300.5uA 90ps 300.5uA)");
    CHECK(lines[3] == "c1 5 0 0.12345p");
    // 置き換えた回路をもう一度変えても位置がずれない
    const Circuit applied = apply_values(c, v);
    CHECK(render(applied, {2, 0.1, 1, 9})[2] == "ib 0 1 pwl(0ps 0uA 5ps 9uA 90ps 9uA)");
}

TEST(adapters, dc_sources_and_unsupported_sources) {
    CHECK_NEAR(parse("vb 1 0 dc 2.5mV").elements[0].nominal, 2.5, 0);
    CHECK_NEAR(parse("ib 1 0 -70uA").elements[0].nominal, -70, 0);
    CHECK_THROWS(parse("vb 1 0 pwl(0 0 1p 1mV 2p 3mV)"), InputError);
    CHECK_THROWS(parse("vb 1 0 sin(0 1 1g)"), InputError);
}

TEST(adapters, directives) {
    const Circuit c = parse("*LMAX= 5\nl1 1 2 2p\n*MIN = 1.5\n*SYN=3\nl2 1 2 2p\n*FIX\nib 0 1 280uA\n*IMAX=300\n"
                            "ib2 0 1 280uA\nr1 1 2 2000");
    CHECK(c.elements[0].min == 1.5 && c.elements[0].max == 5.0 && c.elements[0].sync_group == 3);
    CHECK(c.elements[1].fixed && c.elements[1].min == 0.0);
    CHECK(!c.elements[2].max);                                  // r1: 既定の範囲外なので適用しない
    CHECK(!c.elements[3].max && !c.elements[3].min);            // ib: 既定では制限なし
    CHECK(c.elements[4].max == 300.0);
    CHECK(c.warnings.size() == 1);
    CHECK_THROWS(parse("*FIX\nl1 1 2 2p"), InputError);
    CHECK_THROWS(parse("l1 1 2 abc"), InputError);
    CHECK_THROWS(parse("L1 1 2 2p"), InputError);
}

TEST(adapters, shunt_follows_the_area_only_when_values_are_applied) {
    const Circuit c = parse(model + "b1 3 7 jmod area=2\nRS1 3 7 5.23ohm *Bc=1\nb2 3 7 jmod area=2\nRS2 3 7 4 *SHUNT=8");
    CHECK(c.elements.size() == 2);
    CHECK(c.elements[0].shunt && c.elements[1].shunt);
    CHECK(render(c, {3, 4})[2] == "RS1 3 7 5.23ohm *Bc=1"); // マージン測定
    const Circuit applied = apply_values(c, {3, 4});
    CHECK(applied.lines[4] == "RS2 3 7 2 *SHUNT=8");
    const double r = applied.elements[0].shunt->resistance;
    // 接合抵抗とシャント抵抗を合わせて Bc = 1 に戻る
    const double total = 1 / (1 / r + 3 / 160.0);
    CHECK_NEAR(2 * 3.14159265358979 * 0.3e-3 * total * total * 0.21e-12 / 2.067833848e-15, 1, 1e-6);
    CHECK(c.warnings.size() == 1); // 5.23 と Bc=1 の食い違い
}

TEST(adapters, calc_makes_the_shunt_a_target) {
    const Circuit c = parse("b1 3 7 jmod area=2\nRS1 3 7 5.23ohm *calc");
    CHECK(c.elements.size() == 2);
    CHECK(c.elements[1].name == "RS1" && c.elements[1].kind == ElementKind::Resistor);
}

TEST(adapters, judgement_file) {
    std::istringstream in("B01\n  300 400 1\n\n600  700  -3 1\r\nB02\n 10.5 20 1\n");
    const JudgementSpec spec = parse_judgement(in);
    CHECK(spec.size() == 2 && spec[0].windows.size() == 2);
    CHECK(spec[0].windows[1].phase_pi == -3 && spec[0].windows[1].inverted);
    CHECK(spec[1].windows[0].begin_ps == 10.5);
    std::istringstream missing_name("300 400 1\n"), reversed("B1\n400 300 1\n"), empty("B1\n");
    CHECK_THROWS(parse_judgement(missing_name), InputError);
    CHECK_THROWS(parse_judgement(reversed), InputError);
    CHECK_THROWS(parse_judgement(empty), InputError);
}

TEST(adapters, probe_names_are_compared) {
    const Circuit c = parse("l1 1 2 2p\n.print phase B1.XI10\n.print phase B2");
    CHECK(check_probes(c, {{"B1", {}}, {"b2", {}}}).empty());
    CHECK(check_probes(c, {{"B2", {}}, {"B1", {}}}).size() == 2);
}

TEST(adapters, jsim_print_names) {
    CHECK(jsim_print(".print phase B1.XI10") == ".print phase XI10_B1");
    CHECK(jsim_print(".print phase B1") == ".print phase B1");
    CHECK(jsim_print("l1 1 2 2.5p") == "l1 1 2 2.5p");
}

TEST(adapters, simulators_read_their_own_format) {
    const TempDir d;
    const Circuit c = parse("l1 1 2 2p\n.print phase B1.X1");
    const JosimSimulator josim(script(d, "printf 'time,\"P(B1)\"\\n0,1\\n1e-12,-2e0\\n' > \"$out\"").string());
    const auto a = std::get<Waveforms>(josim.run(c, c.nominal()));
    CHECK(a.phase.size() == 1 && a.phase[0][1] == -2);
    CHECK_NEAR(a.time_ps[1], 1, 1e-9);
    const TempDir e;
    const JsimSimulator jsim(
        script(e, "grep -q 'phase X1_B1' \"$1\" && printf ' 0 1 \\n 1e-12 3 \\n' > \"$out\"").string());
    const auto b = std::get<Waveforms>(jsim.run(c, c.nominal()));
    CHECK(b.phase.size() == 1 && b.phase[0][1] == 3);
}

TEST(adapters, simulator_failures_are_distinguished) {
    const Circuit c = parse("l1 1 2 2p");
    const auto run = [&](const std::string& body, double timeout = 10) {
        const TempDir d;
        return JosimSimulator(script(d, body).string(), timeout).run(c, c.nominal());
    };
    CHECK(failure_of(JosimSimulator("no-such-simulator").run(c, c.nominal())) == FailureKind::NotFound);
    const SimulationResult exited = run("echo broken circuit; exit 3");
    CHECK(failure_of(exited) == FailureKind::Exited);
    CHECK(std::get<SimulationFailure>(exited).detail.find("broken circuit") != std::string::npos);
    CHECK(failure_of(run("exit 0")) == FailureKind::BadOutput);
    CHECK(failure_of(run(": > \"$out\"")) == FailureKind::BadOutput);
    CHECK(failure_of(run("printf 'time,a\\n0,1\\n1e-12,x\\n' > \"$out\"")) == FailureKind::BadOutput);
    const auto start = std::chrono::steady_clock::now();
    CHECK(failure_of(run("exec sleep 20", 0.2)) == FailureKind::TimedOut);
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(5));
}

TEST(adapters, temporary_directory_is_removed) {
    fs::path path;
    {
        const TempDir d;
        path = d.path();
        std::ofstream(path / "x") << "x";
        CHECK(fs::exists(path));
    }
    CHECK(!fs::exists(path));
}

TEST(adapters, config) {
    std::istringstream in("# comment\njosim = /opt/my tools/josim-cli\n");
    const Config c = parse_config(in);
    unsetenv("MARGINX_JOSIM");
    unsetenv("MARGINX_JSIM");
    CHECK(simulator_command(c, "josim") == "/opt/my tools/josim-cli");
    CHECK(simulator_command(c, "jsim") == "jsim");
    setenv("MARGINX_JOSIM", "other", 1);
    CHECK(simulator_command(c, "josim") == "other");
    unsetenv("MARGINX_JOSIM");
    std::istringstream bad("josin = x\n");
    CHECK_THROWS(parse_config(bad), InputError);

    const TempDir d;
    setenv("XDG_CONFIG_HOME", d.path().c_str(), 1);
    CHECK(load_config().empty());
    save_config(c);
    CHECK(load_config() == c);
    unsetenv("XDG_CONFIG_HOME");
}
