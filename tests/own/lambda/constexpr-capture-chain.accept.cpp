// [expr.const.core]/2 permits copy capture of objects created during constant evaluation.
// The constexpr factories isolate that behavior from the unknown receiver in #2140.
constexpr auto hold = [](auto value) { return [=] { return value; }; };
constexpr auto apply = [](auto reader) {
  return [=](auto operation) { return operation(reader()); };
};

constexpr int triple(int value) { return value * 3; }

static_assert(apply(hold(4))(triple) == 12);
static_assert(apply(hold('A'))(hold)() == 'A');
static_assert(apply(hold(0))(hold)() == 0);
