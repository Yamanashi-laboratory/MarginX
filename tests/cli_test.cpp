#include "marginx/cli/options.hpp"
#include "marginx/core/errors.hpp"
#include "test.hpp"

#include <sstream>

using namespace marginx;

TEST(cli, commands) {
    const Options m = parse_arguments({"margin", "ex02", "--method", "step", "--sync", "-d", "--jobs=4"});
    CHECK(m.command == Command::Margin && m.circuit == "ex02" && m.sync && m.details && m.jobs == 4);
    CHECK(m.margin_method == MarginMethod::Step);
    const Options o = parse_arguments({"optimize", "--score", "critical=1,bias=2", "ex02", "--seed", "18446744073709551615"});
    CHECK(o.weights.bias == 2 && o.seed == 18446744073709551615ull);
    CHECK(parse_arguments({}).command == Command::Help);
    CHECK(parse_arguments({"-s"}).command == Command::Setup);
}

TEST(cli, old_style_arguments) {
    const Options o = parse_arguments({"ex02", "-j", "ex01", "-o", "hoge", "-f"});
    CHECK(o.command == Command::Menu && o.circuit == "ex02" && o.judgement == "ex01" && o.output == "hoge" && o.figure);
}

TEST(cli, wrong_arguments) {
    for (const std::vector<std::string>& a : std::vector<std::vector<std::string>>{
             {"margin"}, {"-d"}, {"margin", "a", "b"}, {"margin", "a", "--typo"}, {"margin", "a", "--method", "cgm"},
             {"margin", "a", "--seed", "1"}, {"check", "a", "--sync"}, {"margin", "a", "--jobs", "0"},
             {"margin", "a", "--jobs", "-1"}, {"margin", "a", "-j"}, {"optimize", "a", "--score", "x=1"},
             {"optimize", "a", "--score", "bias=0"}, {"margin", "a", "--timeout", "nan"}, {"margin", "a", "--sync=1"}}) {
        CHECK_THROWS(parse_arguments(a), UsageError);
    }
}

TEST(cli, menu) {
    const auto select = [](const std::string& input) {
        std::istringstream in(input);
        std::ostringstream out;
        Options o = parse_arguments({"ex02"});
        CHECK(run_menu(in, out, o));
        return o;
    };
    CHECK(select("4").margin_method == MarginMethod::Step && select("4").sync);
    CHECK(select("3").margin_method == MarginMethod::Bisect);
    CHECK(select("6 6").weights.bias == 2);
    CHECK(select("7 1").jobs == 1);
    CHECK(select("8 5").simulator == "jsim" && select("8 5").optimize_method == OptimizeMethod::Cmm);
    CHECK_THROWS(select("99"), UsageError);
    CHECK_THROWS(select(""), UsageError);
    CHECK_THROWS(select("8 8"), UsageError);
}
