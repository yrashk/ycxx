// [temp.deduct.general]/9: substitution also checks a lambda body in a trailing return type.
struct WithMember { static constexpr int value = 1; };

template<class T>
auto check(T) -> decltype([] { T::value; }());  //! error
void check(...);

void valid_body() { check(WithMember{}); }
void invalid_body() { check(0); }
