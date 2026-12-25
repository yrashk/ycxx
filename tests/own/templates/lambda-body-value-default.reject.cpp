// [temp.deduct.general]/9: check lambda bodies when a non-type default is used.
using Size = decltype(sizeof(0));
struct WithMember { static constexpr int value = 1; };
struct Fallback {};

template<class T, Size N> int check(T);
template<class Renamed, Size = sizeof([] { Renamed::value; })>  //! error
int check(Renamed);
Fallback check(...);

static_assert(__is_same(decltype(check(WithMember{})), int));
static_assert(__is_same(decltype(check<int, 1>(0)), int));
void invalid_body() { check(0); }
