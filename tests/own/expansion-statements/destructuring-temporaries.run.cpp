// [stmt.expand]: evaluate the initializer once and preserve rvalue member bindings.
struct Record {
  int integer;
  short small;
};

struct Empty {};

int initialized;
Record make_record() {
  ++initialized;
  return {4, 2};
}
Empty make_empty() {
  ++initialized;
  return {};
}

template<class> constexpr bool rvalue = false;
template<class T> constexpr bool rvalue<T&&> = true;

int first_positive(const Record& record) {
  template for (auto member : record) {
    if (member > 0) return member;
  }
  return -1;
}

int until_two(const Record& record) {
  int digits = 0;
  template for (auto member : record) {
    if (member == 4) continue;
    digits = 10 * digits + member;
    if (member == 2) break;
  }
  return digits;
}

int main() {
  int digits = 0;
  template for (auto&& member : make_record()) {
    static_assert(rvalue<decltype(member)>);
    digits = 10 * digits + member;
  }
  if (initialized != 1 || digits != 42) return 1;

  // A zero-member expansion still evaluates its initializer.
  template for (auto&& member : make_empty()) {
    ++digits;
  }
  if (initialized != 2 || digits != 42) return 2;

  if (first_positive({4, 2}) != 4 || first_positive({0, 2}) != 2 || first_positive({0, 0}) != -1) return 3;
  if (until_two({4, 2}) != 2 || until_two({2, 3}) != 2) return 4;
  return 0;
}
