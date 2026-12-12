// [over.ics.ref], [dcl.init.ref]/5.4.1: the selected conversion result must bind the parameter.
namespace scalar {
int pick(int&&);
long pick(...);

struct RelatedLvalue { operator int&() const; };
struct ConstLvalue { operator const int&() const; };
struct SpecializedLvalue { template<class T> operator T&() const; };
struct RankedLvalues { operator int&() const; operator short&() const; };
struct RelatedXvalue { operator int&&() const; };
struct PromotedPrvalue { operator short() const; };

static_assert(__is_same(decltype(pick(RelatedLvalue{})), long));
static_assert(__is_same(decltype(pick(ConstLvalue{})), long));
static_assert(__is_same(decltype(pick(SpecializedLvalue{})), long));
static_assert(__is_same(decltype(pick(RankedLvalues{})), long));
static_assert(__is_same(decltype(pick(RelatedXvalue{})), int));
static_assert(__is_same(decltype(pick(PromotedPrvalue{})), int));
}

namespace base {
struct Base {};
struct Derived : Base {};
struct RelatedLvalue { operator Derived&() const; };
struct RelatedXvalue { operator Derived&&() const; };

int pick(Base&&);
long pick(...);
static_assert(__is_same(decltype(pick(RelatedLvalue{})), long));
static_assert(__is_same(decltype(pick(RelatedXvalue{})), int));
}

namespace constructor {
struct Source {};
struct Target { Target(Source); };

int pick(Target&&);
long pick(...);
static_assert(__is_same(decltype(pick(Source{})), int));
}
