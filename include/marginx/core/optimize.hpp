#pragma once
#include "marginx/core/circuit.hpp"
#include "marginx/core/margin.hpp"

#include <cstdint>
#include <vector>

namespace marginx {

// 素子ごとの上下限に収める
double limit_value(const Element&, double value);

// 有効数字6桁。計算に使った値と出力ファイルの値を一致させる
double round_value(double value);

// Critical Margin Method: 素子をマージンの中央へ動かす。同期グループも揃える
Values center_element(const Circuit&, ElementId, const Margin&);

struct Sample {
    Values values;
    bool passed = false;
};

// Center of Gravity Method の1サンプル。(seed, iteration, index) だけで決まる
Values draw_sample(const Circuit&, double local_sigma, std::uint64_t seed, std::uint32_t iteration, std::uint32_t index);

// 動作したサンプルの重心へ動かす。
// failure_weight が 0 でなければ、動作しなかったサンプルの重心から遠ざける項を加える
Values cgm_update(const Circuit&, const std::vector<Sample>&, double failure_weight);

}
