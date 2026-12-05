// #2595: an unnamed enumeration followed by init-declarators ([dcl.enum], [dcl.decl]), at
// namespace scope and as a class member with a default member initializer, as `<regex>`'s
// `enum { … } kind = __chr;` does. Its variables have the enumeration's own type.
// EXIT: 0
enum { red, green, blue } color = green, other;
enum : unsigned char { small, large } size{large};

struct Atom {
  enum { chr, cls, neg } kind = chr;
  int arg = 0;
};

struct Pair {
  enum { first = 3, second } a, b = second;
};

static_assert(__is_same(decltype(color), decltype(other)));
static_assert(__is_same(decltype(color), decltype(red)));
static_assert(!__is_same(decltype(color), int));
static_assert(sizeof(size) == 1);
static_assert(__is_same(decltype(Atom::kind), decltype(Atom::chr)));

int main() {
  if (color != green || other != red || size != large) return 1;
  Atom a;
  if (a.kind != Atom::chr) return 2;
  Atom b{Atom::neg, 4};
  if (b.kind != Atom::neg || b.arg != 4) return 3;
  b.kind = Atom::cls;
  if (b.kind + 0 != 1) return 4;
  Pair p{Pair::first};
  if (p.a != Pair::first || p.b != Pair::second || p.b - p.a != 1) return 5;
  other = blue;
  return other == blue ? 0 : 6;
}
