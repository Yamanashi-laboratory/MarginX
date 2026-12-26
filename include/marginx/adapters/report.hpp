#pragma once
#include "marginx/core/margin.hpp"

#include <filesystem>
#include <iosfwd>
#include <string>

namespace marginx {

void print_chart(std::ostream&, const Circuit&, const Margins&);
void print_details(std::ostream&, const Circuit&, const Margins&);

// result_<name>.txt と result_<name>.csv、scripts/margin.py が読む result.csv を書く
void write_results(const std::string& name, const Circuit&, const Margins&, const std::string& note);

// python3 と matplotlib でグラフを表示する。失敗したら false
bool show_figure(const std::filesystem::path& csv);

}
