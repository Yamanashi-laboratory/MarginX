#include "marginx/adapters/netlist.hpp"
#include "marginx/app/analysis.hpp"
#include "marginx/core/errors.hpp"
#include "marginx/support/parallel.hpp"
#include "test.hpp"

#include <atomic>
#include <sstream>

using namespace marginx;

namespace {

// l1 が 8..20、ib が 150..450 のときだけ動作する
class FakeSimulator : public Simulator {
public:
    mutable std::atomic<int> runs{0};
    int fail_after = 1 << 30;
    SimulationResult run(const Circuit&, const Values& v) const override {
        if (runs++ >= fail_after) return SimulationFailure{FailureKind::Exited, "broken"};
        const bool ok = v[0] >= 8 && v[0] <= 20 && v[1] >= 150 && v[1] <= 450;
        Waveforms w;
        w.phase.resize(1);
        for (int t = 0; t < 10; t++) {
            w.time_ps.push_back(t);
            w.phase[0].push_back(ok && t > 4 ? 4 : 0);
        }
        return w;
    }
};
const JudgementSpec spec{{"B1", {{0, 9, 1, false}}}};

Circuit circuit(const std::string& l1, const std::string& after = "") {
    std::istringstream in("l1 1 2 " + l1 + "\n" + after + "ib 0 1 280uA\n.FILE a.csv\n");
    return parse_circuit(in);
}

}

TEST(app, parallel_for_runs_everything_and_reports_errors) {
    std::vector<int> hits(1000);
    std::size_t last = 0;
    parallel_for(hits.size(), 8, [&](std::size_t i) { hits[i]++; }, [&](std::size_t done) { last = done; });
    CHECK(hits == std::vector<int>(1000, 1));
    CHECK(last == 1000);
    CHECK_THROWS(parallel_for(100, 8, [](std::size_t i) { if (i == 5) throw InputError("x"); }), InputError);
    parallel_for(0, 8, [](std::size_t) {});
}

TEST(app, margins) {
    const FakeSimulator simulator;
    const Session session{simulator, spec, 4};
    const auto m = measure_margins(session, circuit("10p"), MarginMethod::Bisect, false);
    CHECK(m && m->size() == 2);
    CHECK_NEAR((*m)[0].lower.percent, -20, 0.11);
    CHECK_NEAR((*m)[1].upper.value, 450, 0.3);
}

TEST(app, a_broken_circuit_has_no_margin) {
    const FakeSimulator simulator;
    const Session session{simulator, spec, 4};
    CHECK(!measure_margins(session, circuit("5p"), MarginMethod::Bisect, false));
    CHECK(simulator.runs == 1);
    CHECK(!optimize_cmm(session, circuit("5p")));
    CHECK(!optimize_cgm(session, circuit("5p"), {}));
}

TEST(app, a_simulator_failure_is_not_a_margin) {
    FakeSimulator simulator;
    simulator.fail_after = 10;
    const Session session{simulator, spec, 4};
    CHECK_THROWS(measure_margins(session, circuit("10p"), MarginMethod::Bisect, false), SimulationError);
}

TEST(app, cmm_centers_the_critical_element) {
    const FakeSimulator simulator;
    const Session session{simulator, spec, 4};
    const auto r = optimize_cmm(session, circuit("10p"));
    CHECK(r.has_value());
    CHECK_NEAR(r->circuit.elements[0].nominal, 14, 0.1);
    const auto fixed = optimize_cmm(session, circuit("10p", "*FIX\n"));
    CHECK_NEAR(fixed->circuit.elements[0].nominal, 10, 0);
}

TEST(app, cgm_is_reproducible_and_improves) {
    const FakeSimulator simulator;
    CgmOptions options;
    options.seed = 7;
    options.iterations = 30;
    const Session serial{simulator, spec, 1}, parallel{simulator, spec, 8};
    const auto a = optimize_cgm(serial, circuit("9p"), options), b = optimize_cgm(parallel, circuit("9p"), options);
    CHECK(a && b);
    CHECK(a->circuit.lines == b->circuit.lines);
    CHECK(a->margins[0].smaller_side() > 20);
    // 単位を無視した既定の範囲で 10uA に制限されない
    CHECK(a->circuit.elements[1].nominal > 150);
}
