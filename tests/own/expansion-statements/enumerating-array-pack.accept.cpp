// [stmt.expand]: list expansion preserves each array's element type and bound.
constexpr int digits(const short (&array)[2]) { return 10 * array[0] + array[1]; }
constexpr int digits(const int (&array)[3]) { return 10 * array[1] + array[2]; }

consteval int encode(auto const&... arrays) {
  int result = 0;
  template for (auto const& array : {arrays...}) {
    result = 100 * result + digits(array);
  }
  return result;
}

constexpr short pair[] = {1, 2};
constexpr int triple[] = {9, 3, 4};
static_assert(encode(pair, triple) == 1234);
static_assert(encode(triple, pair, triple) == 341234);
static_assert(encode() == 0);
