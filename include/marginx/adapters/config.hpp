#pragma once
#include <filesystem>
#include <iosfwd>
#include <map>
#include <string>

namespace marginx {

// "key = value" の行。'#' で始まる行は無視する
using Config = std::map<std::string, std::string>;

Config parse_config(std::istream&);

// $XDG_CONFIG_HOME/marginx/config、なければ ~/.config/marginx/config
std::filesystem::path config_path();
Config load_config();              // ファイルがなければ空
void save_config(const Config&);

// 環境変数 (MARGINX_JOSIM / MARGINX_JSIM) > 設定ファイル > 既定値
std::string simulator_command(const Config&, const std::string& simulator);

}
