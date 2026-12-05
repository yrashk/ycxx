// #1620 [expr.prim.lambda.closure], [expr.call], [stmt.if], [temp.inst]
template <class F>
constexpr int dispatch(F& f) {
  return f();
}

template <class T>
constexpr int bridge(int n) {
  auto fn = [n] { return n; };
  if consteval {
    return dispatch(fn);
  } else {
    return dispatch(fn) + 1;
  }
}

static_assert(bridge<int>(7) == 7);

int main() {
  volatile int n = 7;
  return bridge<int>(n) - 8;
}
