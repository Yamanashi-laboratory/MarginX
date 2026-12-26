#pragma once
#include "marginx/core/margin.hpp"

#include <cstdint>
#include <iosfwd>
#include <optional>
#include <string>
#include <vector>

namespace marginx {

enum class Command { Help, Setup, Menu, Check, Margin, Optimize };
enum class OptimizeMethod { Cmm, Cgm };

struct Options {
    Command command = Command::Help;
    std::string circuit;
    std::string judgement; // 拡張子なし。空なら circuit と同じ名前
    std::string output;    // 拡張子なし。空なら <circuit>_out
    std::string simulator = "josim";
    std::string simulator_command; // 空なら環境変数・設定ファイルに従う
    bool details = false, figure = false;
    unsigned jobs = 0;     // 0 なら CPU 数
    double timeout_seconds = 60;

    MarginMethod margin_method = MarginMethod::Bisect;
    bool sync = false;

    OptimizeMethod optimize_method = OptimizeMethod::Cgm;
    ScoreWeights weights;
    std::optional<std::uint64_t> seed;
    unsigned iterations = 500, samples = 100;
    double failure_weight = 0;
};

// 誤りがあれば UsageError を投げる
Options parse_arguments(const std::vector<std::string>& arguments);
ScoreWeights parse_score(const std::string&);

// 対話メニュー。実行する内容を options に書き込む。何もしない場合は false
bool run_menu(std::istream&, std::ostream&, Options&);
void run_setup(std::istream&, std::ostream&);

void print_title(std::ostream&);
void print_help(std::ostream&);

}
