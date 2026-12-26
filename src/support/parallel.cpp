#include "marginx/support/parallel.hpp"

#include <algorithm>
#include <atomic>
#include <exception>
#include <mutex>
#include <thread>
#include <vector>

namespace marginx {

void parallel_for(std::size_t count, unsigned jobs, const std::function<void(std::size_t)>& body,
                  const std::function<void(std::size_t)>& progress) {
    std::atomic<std::size_t> next{0};
    std::atomic<bool> stopped{false};
    std::mutex mutex;
    std::size_t done = 0;
    std::exception_ptr error;

    const auto work = [&] {
        while (!stopped) {
            const std::size_t i = next++;
            if (i >= count) return;
            try {
                body(i);
                const std::lock_guard<std::mutex> lock(mutex);
                done++;
                if (progress) progress(done);
            } catch (...) {
                const std::lock_guard<std::mutex> lock(mutex);
                if (!error) error = std::current_exception();
                stopped = true;
            }
        }
    };

    std::vector<std::thread> threads;
    const std::size_t workers = std::min<std::size_t>(std::max(jobs, 1u), count);
    try {
        for (std::size_t i = 1; i < workers; i++) threads.emplace_back(work);
    } catch (...) {
        // スレッドを増やせなければ、作れた分だけで続ける
    }
    work();
    for (std::thread& t : threads) t.join();
    if (error) std::rethrow_exception(error);
}

}
