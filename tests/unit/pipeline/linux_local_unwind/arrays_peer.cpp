// The native side of linux_local_unwind's arrays (#2162): `Element`'s members, which count what
// they build and end, and the expected counts. They run the same against the peer compiler's own
// build of the scenarios.
extern "C" void array_default();
extern "C" void array_value();
extern "C" void array_partial();
extern "C" void array_member();
extern "C" void array_copy();

namespace {
int built, copied, ended;
int throw_at = -1;  // the default constructor throws when `built` reaches it, a copy at 10 + `copied`

void raise_at(int at) {
  if (at == throw_at) throw at;
}
}  // namespace

struct Element {
  int id;
  Element();
  Element(int);
  Element(const Element&);
  ~Element();
};
Element::Element() : id(built) {
  raise_at(built);
  ++built;
}
Element::Element(int value) : id(value) {}  // `outer` (9) and a written element (5)
Element::Element(const Element& other) : id(other.id) {
  raise_at(10 + copied);
  ++copied;
}
Element::~Element() {
  if (id != 9) ++ended;
}

namespace {
struct Case {
  void (*scenario)();
  int at;
  int built, copied, ended;
  bool caught;
};

constexpr Case cases[] = {
  {array_default, -1, 3, 0, 3, false}, {array_default, 0, 0, 0, 0, true},  {array_default, 1, 1, 0, 1, true},
  {array_default, 2, 2, 0, 2, true},   {array_value, -1, 3, 0, 3, false},  {array_value, 1, 1, 0, 1, true},
  {array_value, 2, 2, 0, 2, true},     {array_partial, -1, 2, 0, 3, false}, {array_partial, 0, 0, 0, 1, true},
  {array_partial, 1, 1, 0, 2, true},   {array_member, -1, 3, 0, 3, false}, {array_member, 1, 1, 0, 1, true},
  {array_member, 2, 2, 0, 2, true},    {array_copy, -1, 3, 3, 6, false},   {array_copy, 10, 3, 0, 3, true},
  {array_copy, 11, 3, 1, 4, true},     {array_copy, 12, 3, 2, 5, true},
};
}  // namespace

// 0, or 1 plus the index of the first case whose counts differ.
int main() {
  for (int i = 0; i < int(sizeof cases / sizeof cases[0]); ++i) {
    const Case& c = cases[i];
    built = copied = ended = 0;
    throw_at = c.at;
    bool caught = false;
    try {
      c.scenario();
    } catch (int) {
      caught = true;
    }
    if (built != c.built || copied != c.copied || ended != c.ended || caught != c.caught) return 1 + i;
  }
  return 0;
}
