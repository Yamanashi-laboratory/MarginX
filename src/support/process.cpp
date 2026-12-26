#include "marginx/support/process.hpp"

#include "marginx/core/errors.hpp"

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <sstream>
#include <sys/wait.h>
#include <system_error>
#include <thread>
#include <unistd.h>

namespace marginx {

namespace fs = std::filesystem;

std::atomic<bool> interrupted{false};

TempDir::TempDir() {
    std::string pattern = (fs::temp_directory_path() / "marginx-XXXXXX").string();
    if (!mkdtemp(pattern.data())) throw std::system_error(errno, std::generic_category(), "can't create " + pattern);
    path_ = pattern;
}

TempDir::~TempDir() {
    std::error_code ignored;
    fs::remove_all(path_, ignored);
}

std::optional<std::string> find_executable(const std::string& command) {
    const auto usable = [](const fs::path& p) {
        std::error_code ignored;
        return fs::is_regular_file(p, ignored) && access(p.c_str(), X_OK) == 0;
    };
    if (command.empty()) return std::nullopt;
    if (command.find('/') != std::string::npos) {
        if (usable(command)) return fs::absolute(command).string();
        return std::nullopt;
    }
    const char* path = std::getenv("PATH");
    std::istringstream directories(path ? path : "");
    for (std::string directory; std::getline(directories, directory, ':');) {
        const fs::path candidate = fs::path(directory.empty() ? "." : directory) / command;
        if (usable(candidate)) return fs::absolute(candidate).string();
    }
    return std::nullopt;
}

ProcessResult run_process(const ProcessOptions& options) {
    // fork 後の子はメモリ確保ができないので、必要なものは先に用意する
    std::vector<char*> arguments;
    for (const std::string& a : options.arguments) arguments.push_back(const_cast<char*>(a.c_str()));
    arguments.push_back(nullptr);
    const std::string output = options.output.empty() ? "/dev/null" : options.output.string();
    const std::string directory = options.directory.string();

    const pid_t pid = fork();
    if (pid < 0) throw std::system_error(errno, std::generic_category(), "fork");
    if (pid == 0) {
        const int in = open("/dev/null", O_RDONLY);
        const int out = open(output.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (in < 0 || out < 0 || dup2(in, 0) < 0 || dup2(out, 1) < 0 || dup2(out, 2) < 0) _exit(126);
        if (!directory.empty() && chdir(directory.c_str()) != 0) _exit(126);
        execv(arguments[0], arguments.data());
        _exit(127);
    }

    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::duration<double>(options.timeout_seconds);
    auto pause = std::chrono::microseconds(200);
    int status = 0;
    while (true) {
        const pid_t done = waitpid(pid, &status, WNOHANG);
        if (done == pid) break;
        if (done < 0 && errno != EINTR) throw std::system_error(errno, std::generic_category(), "waitpid");
        const bool timed_out = Clock::now() >= deadline;
        if (timed_out || interrupted) {
            kill(pid, SIGKILL);
            while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
            if (!timed_out) throw Cancelled();
            return {true, 0};
        }
        std::this_thread::sleep_for(pause);
        pause = std::min(pause * 2, std::chrono::microseconds(5000));
    }
    if (interrupted) throw Cancelled();
    return {false, WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status)};
}

}
