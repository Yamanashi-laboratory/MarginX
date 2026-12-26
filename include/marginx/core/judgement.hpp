#pragma once
#include <cstddef>
#include <string>
#include <variant>
#include <vector>

namespace marginx {

struct Window {
    double begin_ps = 0, end_ps = 0;
    double phase_pi = 0;   // pi 単位
    bool inverted = false; // true なら「越えないこと」を求める
};

struct ProbeRule {
    std::string name;
    std::vector<Window> windows;
};
using JudgementSpec = std::vector<ProbeRule>; // .print と同じ順序

struct Waveforms {
    std::vector<double> time_ps;
    std::vector<std::vector<double>> phase; // [素子][時刻]
};

struct Pass {};
struct Violation {
    std::size_t probe, window;
};
using Verdict = std::variant<Pass, Violation>;

// 時間帯の最初の値から見て、しきい値を反対側へ越えればOK
Verdict judge(const Waveforms&, const JudgementSpec&);

}
