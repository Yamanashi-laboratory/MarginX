#include "marginx/core/errors.hpp"
#include "marginx/core/judgement.hpp"
#include "marginx/core/margin.hpp"
#include "marginx/core/optimize.hpp"
#include "test.hpp"

using namespace marginx;

namespace {

Circuit one(double nominal, ElementKind kind = ElementKind::Inductor) {
    Circuit c;
    Element e;
    e.name = "X";
    e.kind = kind;
    e.nominal = nominal;
    c.elements.push_back(e);
    return c;
}

Operates between(double low, double high) {
    return [=](const Values& v) { return v[0] >= low && v[0] <= high; };
}

bool passed(const Verdict& v) { return std::holds_alternative<Pass>(v); }

}

TEST(core, si_prefixes) {
    CHECK(si_multiplier("meg") == 1e6);
    CHECK(si_multiplier("MEGohm") == 1e6);
    CHECK(si_multiplier("mohm") == 1e-3);
    CHECK(si_multiplier("ohm") == 1);
    CHECK(si_multiplier("pH") == 1e-12);
    CHECK(si_multiplier("") == 1);
}

TEST(core, format_value_keeps_small_values) {
    CHECK(format_value(0.086) == "0.086");
    CHECK(format_value(0.00008612345) == "0.00008612345");
    CHECK(format_value(280) == "280");
    CHECK(format_value(-1.5) == "-1.5");
    CHECK(format_value(0) == "0");
}

TEST(core, judge_requires_crossing_from_the_start_side) {
    Waveforms w;
    for (int t = 0; t < 10; t++) w.time_ps.push_back(t);
    w.phase = {{0, 0, 0, 0, 4, 4, 4, 4, 4, 4}};
    CHECK(passed(judge(w, {{"B1", {{0, 6, 1, false}}}})));
    CHECK(!passed(judge(w, {{"B1", {{0, 4, 1, false}}}})));
    CHECK(!passed(judge(w, {{"B1", {{5, 9, 1, false}}}}))); // 既に越えている
    CHECK(passed(judge(w, {{"B1", {{5, 9, 1, true}}}})));   // 越えないことを求める
    const Verdict v = judge(w, {{"B1", {{0, 6, 1, false}, {6, 9, 3, false}}}});
    CHECK(!passed(v) && std::get<Violation>(v).window == 1);
}

TEST(core, judge_rejects_mismatched_input) {
    Waveforms w;
    w.time_ps = {0, 1, 2};
    w.phase = {{0, 0, 0}};
    CHECK_THROWS(judge(w, {{"B1", {{0, 9, 1, false}}}}), InputError);
    CHECK_THROWS(judge(w, {{"B1", {}}, {"B2", {}}}), InputError);
}

TEST(core, margins_of_positive_and_negative_values) {
    for (const MarginMethod method : {MarginMethod::Bisect, MarginMethod::Step}) {
        const Margin p = find_margin(one(10), 0, method, false, between(7, 12.5));
        CHECK_NEAR(p.lower.percent, -30, 0.11);
        CHECK_NEAR(p.upper.percent, 25, 0.11);
        CHECK(!p.lower.reached_search_limit && !p.upper.reached_search_limit);
        const Margin n = find_margin(one(-10), 0, method, false, between(-12.5, -7));
        CHECK_NEAR(n.lower.value, -12.5, 0.011);
        CHECK_NEAR(n.lower.percent, -25, 0.11);
        CHECK_NEAR(n.upper.value, -7, 0.011);
        CHECK_NEAR(n.upper.percent, 30, 0.11);
    }
}

TEST(core, margin_reports_the_search_limit) {
    for (const MarginMethod method : {MarginMethod::Bisect, MarginMethod::Step}) {
        const Margin m = find_margin(one(10), 0, method, false, between(-1e9, 1e9));
        CHECK(m.lower.reached_search_limit && m.upper.reached_search_limit);
        CHECK_NEAR(m.upper.percent, 100, 1e-9);
        const Margin k = find_margin(one(0.8, ElementKind::Coupling), 0, method, false, between(-9, 9));
        CHECK_NEAR(k.upper.value, 1, 1e-9);
    }
    CHECK_THROWS(find_margin(one(0), 0, MarginMethod::Bisect, false, between(-1, 1)), InputError);
}

TEST(core, margin_moves_the_sync_group_together) {
    Circuit c = one(10);
    c.elements.push_back(c.elements[0]);
    c.elements[0].sync_group = c.elements[1].sync_group = 1;
    const Operates sum = [](const Values& v) { return v[0] + v[1] <= 25; };
    CHECK_NEAR(find_margin(c, 0, MarginMethod::Bisect, false, sum).upper.value, 15, 0.02);
    CHECK_NEAR(find_margin(c, 0, MarginMethod::Bisect, true, sum).upper.value, 12.5, 0.02);
}

TEST(core, critical_element_and_score) {
    Circuit c = one(1);
    c.elements.push_back(one(1, ElementKind::CurrentSource).elements[0]);
    const Margins m{{{0.7, -30, false}, {1.4, 40, false}}, {{0.8, -20, false}, {1.1, 10, false}}};
    CHECK(critical_element(c, m, false) == ElementId{0});
    CHECK(critical_element(c, m, true) == ElementId{1});
    CHECK_NEAR(score(c, m, {1, 2, 0, 0}), 50, 1e-9);
    CHECK_NEAR(score(c, m, {0, 0, 1, 1}), 70, 1e-9);
    CHECK(!critical_element(one(1), {m[0]}, true));
}

TEST(core, samples_depend_only_on_their_number) {
    Circuit c = one(10);
    c.elements.push_back(c.elements[0]);
    c.elements[1].fixed = true;
    const Values a = draw_sample(c, 0.1, 42, 3, 7);
    CHECK(a == draw_sample(c, 0.1, 42, 3, 7));
    CHECK(a != draw_sample(c, 0.1, 42, 3, 8));
    CHECK(a != draw_sample(c, 0.1, 43, 3, 7));
    CHECK(a[1] == 10);
}

TEST(core, cgm_update_uses_failures_only_when_weighted) {
    Circuit c = one(10);
    const std::vector<Sample> samples{{{11}, true}, {{13}, true}, {{6}, false}, {{8}, false}};
    CHECK_NEAR(cgm_update(c, samples, 0)[0], 12, 1e-9);
    CHECK_NEAR(cgm_update(c, samples, 1)[0], 12 + 0.5 * (10 - 7), 1e-9);
    c.elements[0].max = 11.5;
    CHECK_NEAR(cgm_update(c, samples, 0)[0], 11.5, 1e-9);
    c.elements[0].fixed = true;
    CHECK_NEAR(cgm_update(c, samples, 0)[0], 10, 1e-9);
}

TEST(core, center_element) {
    CHECK_NEAR(center_element(one(10), 0, {{8, -20, false}, {16, 60, false}})[0], 12, 1e-9);
    CHECK_NEAR(center_element(one(-10), 0, {{-16, -60, false}, {-8, 20, false}})[0], -12, 1e-9);
}
