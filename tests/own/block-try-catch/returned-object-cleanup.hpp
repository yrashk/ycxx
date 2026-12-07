#include "../coverage-checks.h"

int trace;

struct Guard {
  int digit;
  bool raises;

  ~Guard() noexcept(false) {
    trace = trace * 10 + digit;
    if (raises) throw digit;
  }
};

struct Result {
  Result() {}
  Result(const Guard&, const Guard&) {}
  ~Result() { trace = trace * 10 + 9; }
};

struct Local {
  Local(const Guard&, const Guard&, bool fails) {
    trace = trace * 10 + 9;
    if (fails) throw 6;
  }
  ~Local() { trace = trace * 10 + 8; }
};

Result returns_through_handler() {
  try {
    Guard older{1, false};
    Guard newer{2, true};
    return Result{};
  } catch (int code) {
    if (code == 2) trace = trace * 10 + 4;
  }
  return Result{};
}

Result propagates_through_return_operands() {
  Guard local{1, false};
  return Result{Guard{2, false}, Guard{3, true}};
}

int initializer_cleanup(bool constructor_fails) {
  trace = 0;
  try {
    Guard older{1, false};
    Local local{Guard{2, false}, Guard{3, !constructor_fails}, constructor_fails};
  } catch (int code) {
    if (code != (constructor_fails ? 6 : 3)) return -1;
    trace = trace * 10 + 4;
  }
  return trace;
}

int main() {
  ycxx_test::Checks<4> checks;
  bool handled;
  {
    Result result = returns_through_handler();
    handled = trace == expected_local_trace;
  }
  checks.check("result-after-handler", handled && trace == expected_local_trace * 10 + 9);

  trace = 0;
  bool operands_cleaned = false;
  try {
    Result result = propagates_through_return_operands();
  } catch (int code) {
    operands_cleaned = code == 3 && trace == expected_operand_trace;
  }
  checks.check("return-operands", operands_cleaned);
  checks.check("initialized-local", initializer_cleanup(false) == expected_initialized_trace);
  checks.check("failed-constructor", initializer_cleanup(true) == 93214);
  checks.report();
  return checks.passed() ? 0 : 1;
}
