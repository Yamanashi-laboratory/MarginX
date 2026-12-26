#include "test.hpp"

int failures = 0;

std::vector<TestCase>& test_cases() {
    static std::vector<TestCase> cases;
    return cases;
}

int main(int argc, char* argv[]) {
    const std::string group = argc > 1 ? argv[1] : "";
    int executed = 0;
    for (const TestCase& test : test_cases()) {
        if (!group.empty() && test.group != group) continue;
        executed++;
        const int before = failures;
        try {
            test.body();
        } catch (const std::exception& e) {
            failures++;
            std::cerr << "unexpected exception: " << e.what() << '\n';
        }
        std::cout << (failures == before ? "ok      " : "FAILED  ") << test.group << '.' << test.name << '\n';
    }
    return executed == 0 || failures != 0;
}
