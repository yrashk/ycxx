// [class.friend]/3, [temp.variadic]. Non-class entries are ignored and an empty
// pack adds no declarations. A cv-qualified class still becomes a friend.
// XFAIL: ycxx does not support variadic friend declarations (#259).
struct Inspector;
enum class Category { internal };

template<class... Friends>
class Meter {
  friend Friends...;
  int reading = 27;

public:
  int offset() const { return reading + 1; }
};

using MixedMeter = Meter<int, int*, Category, const Inspector>;
struct Inspector {
  static int read(const MixedMeter& meter) { return meter.reading; }
};

int main() {
  Meter<> empty;
  MixedMeter mixed;
  return empty.offset() != 28 || Inspector::read(mixed) != 27;
}
