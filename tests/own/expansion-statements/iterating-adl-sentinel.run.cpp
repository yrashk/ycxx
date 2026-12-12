// [stmt.expand]/6: count by incrementing to the sentinel, then bind each element.
// XFAIL: clang Clang 23.1.6 rejects the iterating expansion.
namespace ranges {
int values[] = {1, 2, 3, 4};

struct Iterator {
  int* current;

  constexpr Iterator& operator++() { ++current; return *this; }
  constexpr int& operator*() const { return *current; }
  friend constexpr long operator-(Iterator a, Iterator b) { return a.current - b.current; }
  friend constexpr Iterator operator+(Iterator a, long offset) { return {a.current + offset}; }
};

struct Sentinel { int* limit; };
constexpr bool operator!=(Iterator it, Sentinel end) { return it.current != end.limit; }

struct Range {
  int* first;
  int* last;

  friend constexpr Iterator begin(Range range) { return {range.first}; }
  friend constexpr Sentinel end(Range range) { return {range.last}; }
};

constexpr Range all{values, values + 4};
constexpr Range empty{values, values};

struct Provider {
  static constexpr const Range& get() { return all; }
};
}

template<class Provider>
int first_two() {
  int sum = 0;
  template for (int& element : Provider::get()) {
    sum += element;
    if (sum == 3) break;
  }
  return sum;
}

int main() {
  if (first_two<ranges::Provider>() != 3) return 1;
  int digits = 0;
  template for (int& element : ranges::all) {
    if (element == 2) continue;
    element += 3;
    digits = 10 * digits + element;
    if (element == 6) break;
  }
  template for (int& element : ranges::empty) {
    element = -1;
  }
  return digits == 46 && ranges::values[0] == 4 && ranges::values[1] == 2 &&
         ranges::values[2] == 6 && ranges::values[3] == 4 ? 0 : 1;
}
