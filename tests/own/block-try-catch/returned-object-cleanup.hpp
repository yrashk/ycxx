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
  {
    Result result = returns_through_handler();
    if (trace != expected_local_trace) return 1;
  }
  if (trace != expected_local_trace * 10 + 9) return 2;

  trace = 0;
  try {
    Result result = propagates_through_return_operands();
    return 4;
  } catch (int code) {
    if (code != 3 || trace != expected_operand_trace) return 3;
  }
  if (initializer_cleanup(false) != expected_initialized_trace) return 5;
  if (initializer_cleanup(true) != 93214) return 6;
  return 0;
}
