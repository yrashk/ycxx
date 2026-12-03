// [conv.general]/4, [dcl.pre]/10, [stmt.if]/2, [except.spec]/3, [over.match.conv]/1.1
struct Flag {
  int v;
  constexpr explicit operator bool() const noexcept { return v != 0; }
};

template <class T> struct Box {
  T v;
  constexpr explicit operator bool() const { return v != T(0); }
};

static_assert(Flag{1});
static_assert(!Flag{0});
static_assert(Flag{1} && Flag{2});
static_assert(Flag{0} || Flag{3});
static_assert(Flag{1} ? true : false);
static_assert(Box<int>{4});
static_assert(!Box<char>{0});

constexpr int pick(Flag f) {
  if constexpr (Flag{1}) {
    if (f) return 1;
  }
  return 0;
}
static_assert(pick(Flag{5}) == 1 && pick(Flag{0}) == 0);

void g() noexcept(Flag{1});
static_assert(noexcept(g()));
