#pragma once
#include <stdexcept>

namespace marginx {

// 引数の誤り
struct UsageError : std::runtime_error { using std::runtime_error::runtime_error; };
// 回路・判定・設定ファイルの誤り
struct InputError : std::runtime_error { using std::runtime_error::runtime_error; };
// シミュレータを実行できなかった（回路の動作NGとは別）
struct SimulationError : std::runtime_error { using std::runtime_error::runtime_error; };
// Ctrl-C による中断
struct Cancelled : std::runtime_error { Cancelled() : std::runtime_error("interrupted") {} };

}
