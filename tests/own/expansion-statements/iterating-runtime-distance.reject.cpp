// [stmt.expand]/6: the distance must be available during immediate evaluation.
struct Range {
  const int* first;
  const int* last;

  constexpr const int* begin() const { return first; } //! error[gcc]
  constexpr const int* end() const { return last; }
};

constexpr int values[] = {1, 2, 3};

int sum(const int* limit) {
  int result = 0;
  template for (int element : Range{values, limit}) { //! error[ycxx] //! error[clang]
    result += element;
  }
  return result;
}
