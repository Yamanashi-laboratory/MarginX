#pragma once
#include "marginx/core/circuit.hpp"
#include "marginx/core/judgement.hpp"

#include <filesystem>
#include <iosfwd>
#include <string>
#include <vector>

namespace marginx {

// 小文字で始まる素子の行を対象として読む
Circuit parse_circuit(std::istream&);
void write_lines(std::ostream&, const std::vector<std::string>& lines, bool ends_with_newline);

JudgementSpec parse_judgement(std::istream&);

// "ex02" なら ex02.cir、なければ ex02.inp を探す
std::filesystem::path find_circuit(const std::string& name);
Circuit load_circuit(const std::filesystem::path&);
JudgementSpec load_judgement(const std::filesystem::path&);
void save_circuit(const std::filesystem::path&, const Circuit&);

// .print と判定ファイルの対応を確かめ、名前の違いを警告として返す
std::vector<std::string> check_probes(const Circuit&, const JudgementSpec&);

bool is_file_directive(const std::string& line);

}
