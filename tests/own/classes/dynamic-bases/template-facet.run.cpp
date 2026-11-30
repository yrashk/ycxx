// #1154 [temp.inst], Itanium C++ ABI §2.5.2, §5.2.3: a class template specialization with a
// keyless dynamic base and an empty nonpolymorphic one, as libycxx's
// `ctype : public locale::facet, public ctype_base`: weak tables, virtual calls through the
// facet, and the empty base at offset zero beside the primary base.
// EXIT: 0

int destroyed;

struct Facet {
  explicit Facet(int refs = 0) noexcept : refs(refs) {}
  virtual ~Facet() { ++destroyed; }
  int refs;
};
struct CtypeBase {
  using mask = unsigned short;
  static constexpr mask space = 1, digit = 2;
};
template <class Char> class Ctype : public Facet, public CtypeBase {
public:
  explicit Ctype(int refs = 0) : Facet(refs) {}
  bool is(mask m, Char c) const { return do_is(m, c); }
  ~Ctype() override { destroyed += 10; }
protected:
  virtual bool do_is(mask m, Char c) const { return (m & space) ? c == ' ' : (m & digit) ? c >= '0' && c <= '9' : false; }
};
struct Mine : Ctype<char> {
  bool do_is(mask, char c) const override { return c == 'x'; }
};

static_assert(sizeof(Ctype<char>) == 16);

bool test(const Ctype<char>& ct, char c) { return ct.is(CtypeBase::digit, c); }

int main() {
  {
    Ctype<char> ct(1);
    if (!test(ct, '7') || test(ct, 'a') || !ct.is(CtypeBase::space, ' ') || ct.refs != 1) return 1;
    Mine mine;
    if (!test(mine, 'x') || test(mine, '7')) return 2;
    const CtypeBase& base = ct;
    if (static_cast<const void*>(&base) != static_cast<const void*>(&ct)) return 3;
  }
  if (destroyed != 22) return 4;
  return 0;
}
