#pragma once
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace marginx {

// 並び順は結果の表示順でもある
enum class ElementKind { Inductor, Coupling, Junction, BiasJunction, Capacitor, Resistor, VoltageSource, CurrentSource };
constexpr std::size_t element_kind_count = 8;

struct TextSpan {
    std::size_t line = 0, offset = 0, length = 0;
};

// *Bc= : Bc から計算,  *SHUNT= : 抵抗 x 面積 が一定
enum class ShuntRule { StewartMcCumber, ConstantProduct };

struct Shunt {
    ShuntRule rule;
    double parameter;
    double resistance;     // ファイルに書かれた単位での値
    std::string unit;
    TextSpan at;
};

struct Element {
    std::string name;
    ElementKind kind = ElementKind::Inductor;
    double nominal = 0;             // ファイルに書かれた単位での値
    std::string unit;               // 数値に続く表記そのまま
    std::vector<TextSpan> value_at; // PWL では同じ振幅が複数回現れる
    bool fixed = false;
    int sync_group = 0;             // 0 は同期なし
    std::optional<double> min, max; // nominal と同じ単位
    std::string model;              // JJ のモデル名（小文字）
    std::optional<Shunt> shunt;
};

// 単位面積あたりの値（SI単位）
struct JunctionModel {
    std::optional<double> critical_current, capacitance, resistance;
};

using ElementId = std::size_t;
using Values = std::vector<double>; // Circuit::elements と同じ順序

struct Circuit {
    std::vector<std::string> lines; // 元のファイルそのまま
    bool ends_with_newline = true;
    std::vector<Element> elements;
    std::map<std::string, JunctionModel> models;
    std::vector<std::string> probes; // .print phase の素子名
    std::vector<std::string> warnings;

    Values nominal() const;
};

inline bool is_bias(ElementKind k) { return k == ElementKind::VoltageSource || k == ElementKind::CurrentSource; }

// SPICE の接頭辞。"meg" と "m" を区別する
double si_multiplier(const std::string& suffix);

// 指数表記を使わずに有効数字10桁で書く
std::string format_value(double value);

// *Bc / *SHUNT から求めたシャント抵抗。shunt.unit の単位で返す
double shunt_resistance(const Circuit&, const Element& junction, double area);

// 素子の値だけを置き換えた回路の行を返す。シャント抵抗は変えない
std::vector<std::string> render(const Circuit&, const Values&);

// 値を新しい基準値にする。面積が変わった JJ のシャント抵抗は計算し直す
Circuit apply_values(const Circuit&, const Values&);

}
