// #1762: a constructor's condition that depends on its class template's parameters is evaluated
// only when it is needed ([except.spec]/13): an invalid condition of one that no expression
// selects is no error.
struct Missing {};
struct Present { static constexpr bool ready = true; };

template<class T> struct Maker {
  Maker() noexcept {}
  Maker(int) noexcept(T::ready) {}
};

Maker<Missing> unused;
static_assert(noexcept(Maker<Missing>()));
static_assert(noexcept(Maker<Present>(1)));
int main() { Maker<Present> made(1); }
