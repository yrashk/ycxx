struct Callable {
  constexpr int operator()() const { return 42; }
};
inline constexpr Callable callable;
template <const auto& F> int invoke() { return F(); }
template int invoke<callable>();
