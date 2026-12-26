#pragma once
// 外部ライブラリに依存しない小さなテスト用マクロ
#include <cmath>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

struct TestCase {
    std::string group, name;
    std::function<void()> body;
};
std::vector<TestCase>& test_cases();
extern int failures;

struct Registration {
    Registration(const char* group, const char* name, std::function<void()> body) {
        test_cases().push_back({group, name, std::move(body)});
    }
};

#define TEST(group, name)                                                \
    static void group##_##name();                                        \
    static const Registration register_##group##_##name(#group, #name, group##_##name); \
    static void group##_##name()

#define CHECK(condition)                                                                    \
    do {                                                                                    \
        if (!(condition)) {                                                                 \
            failures++;                                                                     \
            std::cerr << __FILE__ << ':' << __LINE__ << ": CHECK(" #condition ") failed\n"; \
        }                                                                                   \
    } while (false)

#define CHECK_NEAR(actual, expected, tolerance)                                                          \
    do {                                                                                                 \
        const double a_ = (actual), e_ = (expected);                                                     \
        if (!(std::abs(a_ - e_) <= (tolerance))) {                                                       \
            failures++;                                                                                  \
            std::cerr << __FILE__ << ':' << __LINE__ << ": " #actual " is " << a_ << ", not " << e_ << '\n'; \
        }                                                                                                \
    } while (false)

#define CHECK_THROWS(expression, type)                                                                \
    do {                                                                                              \
        bool thrown_ = false;                                                                         \
        try {                                                                                         \
            (void)(expression);                                                                       \
        } catch (const type&) {                                                                       \
            thrown_ = true;                                                                           \
        }                                                                                             \
        if (!thrown_) {                                                                               \
            failures++;                                                                               \
            std::cerr << __FILE__ << ':' << __LINE__ << ": " #expression " did not throw " #type "\n"; \
        }                                                                                             \
    } while (false)
