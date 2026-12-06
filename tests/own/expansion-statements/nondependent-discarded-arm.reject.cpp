// [stmt.expand], [stmt.if]: the pattern still checks a non-dependent discarded arm.
void check_pattern() {
  bool flag = false;
  template for (auto element : {1, 2}) {
    if constexpr (false) ++flag;  //! error
  }
}
