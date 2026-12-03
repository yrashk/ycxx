// #218 [meta.unary.prop]: a friend of the class still asks from a context unrelated to it, as
// the other traits do.
// XFAIL: gcc GCC 16.2 checks the destructor's access from the trait's context (docs/compatibility.toml, destructibility-trait-access-context).
struct Friend;
class Befriended { friend struct Friend; ~Befriended() {} };
struct Friend {
  static constexpr bool destructible = __is_destructible(Befriended);
  static constexpr bool nothrow = __is_nothrow_destructible(Befriended);
};
static_assert(!Friend::destructible);
static_assert(!Friend::nothrow);

int main() {}
