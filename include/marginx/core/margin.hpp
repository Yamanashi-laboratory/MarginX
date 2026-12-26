#pragma once
#include "marginx/core/circuit.hpp"

#include <functional>
#include <optional>
#include <vector>

namespace marginx {

struct Bound {
    double value = 0;
    double percent = 0;                // 基準値の絶対値に対する変化率
    bool reached_search_limit = false; // 探索範囲の端まで動作した
};

struct Margin {
    Bound lower, upper;
    double smaller_side() const;
};

using Margins = std::vector<Margin>; // Circuit::elements と同じ順序

enum class MarginMethod { Bisect, Step };

using Operates = std::function<bool(const Values&)>;

// 基準値で動作する回路が前提。sync が true なら同期グループをまとめて動かす
Margin find_margin(const Circuit&, ElementId, MarginMethod, bool sync, const Operates&);

// バイアスを除く素子（または電圧・電流源だけ）で最も余裕の小さいもの。対象がなければ nullopt
std::optional<ElementId> critical_element(const Circuit&, const std::vector<Margin>&, bool bias);

struct ScoreWeights {
    double critical = 1, bias = 0, upper = 0, lower = 0;
};
double score(const Circuit&, const std::vector<Margin>&, const ScoreWeights&);

}
