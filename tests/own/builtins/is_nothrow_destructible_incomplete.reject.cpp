// #218 [meta.unary.prop]: an incomplete class operand, or a class asked about inside its own
// definition, is outside the traits' domain.
struct Incomplete;
template <class T> struct Undefined;

bool incomplete() { return __is_nothrow_destructible(Incomplete); } //! error
bool undefined() { return __is_trivially_destructible(Undefined<int>); } //! error
bool array() { return __is_nothrow_destructible(Incomplete[2]); } //! error

struct Open {
  static constexpr bool value = __is_nothrow_destructible(Open); //! error
};

int main() {}
