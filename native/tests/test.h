#pragma once

#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

// A few lines instead of a test framework.

struct Test {
  const char* name;
  std::function<void()> run;
};
inline std::vector<Test>& tests() {
  static std::vector<Test> all;
  return all;
}
inline int& failures() {
  static int count = 0;
  return count;
}
struct AddTest {
  AddTest(const char* name, std::function<void()> run) { tests().push_back({name, std::move(run)}); }
};

#define TEST_NAME2(line) test_##line
#define TEST_NAME(line) TEST_NAME2(line)
#define TEST(name, ...) static const AddTest TEST_NAME(__LINE__)(name, [] __VA_ARGS__);
#define CHECK(...) \
  do { \
    if (!(__VA_ARGS__)) { \
      failures()++; \
      std::printf("  %s:%d: not true: %s\n", __FILE__, __LINE__, #__VA_ARGS__); \
    } \
  } while (0)
#define CHECK_NEAR(a, b, tolerance) \
  do { \
    const double va = (a), vb = (b); \
    if (!(std::abs(va - vb) <= (tolerance))) { \
      failures()++; \
      std::printf("  %s:%d: %s is %g, not %g\n", __FILE__, __LINE__, #a, va, vb); \
    } \
  } while (0)

inline int runTests() {
  int failed = 0;
  for (const Test& test : tests()) {
    const int before = failures();
    test.run();
    const bool ok = failures() == before;
    failed += !ok;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", test.name);
  }
  std::printf("%d of %d tests passed\n", static_cast<int>(tests().size()) - failed, static_cast<int>(tests().size()));
  return failed ? 1 : 0;
}
