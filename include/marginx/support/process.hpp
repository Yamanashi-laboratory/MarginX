#pragma once
#include <atomic>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace marginx {

// Ctrl-C で true になる。run_process と parallel_for が確認する
extern std::atomic<bool> interrupted;

// 終了時に、自分が作ったフォルダだけを削除する
class TempDir {
public:
    TempDir();
    ~TempDir();
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
};

// PATH から探す。見つからなければ nullopt
std::optional<std::string> find_executable(const std::string& command);

struct ProcessOptions {
    std::vector<std::string> arguments; // [0] は実行ファイル
    std::filesystem::path output;       // 標準出力と標準エラーの保存先
    std::filesystem::path directory;    // 空なら現在のフォルダ
    double timeout_seconds = 60;
};
struct ProcessResult {
    bool timed_out = false;
    int exit_code = 0; // シグナルで終了した場合は 128 + 番号
};

// シェルを使わずに実行する
ProcessResult run_process(const ProcessOptions&);

}
