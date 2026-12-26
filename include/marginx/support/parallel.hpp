#pragma once
#include <cstddef>
#include <functional>

namespace marginx {

// body(0) .. body(count - 1) を最大 jobs 本のスレッドで実行する。
// 例外が出たら残りを始めずに、最初の例外を投げ直す。
// progress(完了数) は1スレッドずつ呼ばれる
void parallel_for(std::size_t count, unsigned jobs, const std::function<void(std::size_t)>& body,
                  const std::function<void(std::size_t)>& progress = {});

}
