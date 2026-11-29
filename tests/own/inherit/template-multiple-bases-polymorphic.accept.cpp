// #1794 [class.derived.general]/1, [class.virtual]: a class template with a polymorphic base beside
// a nonpolymorphic one, as libycxx's `ctype : public locale::facet, public ctype_base`, is
// polymorphic through it. Native objects of it need #1154's layout.
struct Facet { virtual ~Facet() {} int refs = 0; };
struct Base { int mask = 5; };
template <class T> struct Ctype : public Facet, public Base { T fill = 3; ~Ctype() override {} };
static_assert(__is_base_of(Base, Ctype<int>) && __is_base_of(Facet, Ctype<int>) && __is_polymorphic(Ctype<int>));
static_assert(!__is_aggregate(Ctype<int>) && !__is_standard_layout(Ctype<int>));
