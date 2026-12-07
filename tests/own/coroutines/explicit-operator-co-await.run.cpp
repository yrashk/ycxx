// CHECKS: free-pointer member-pointer
#include "../coverage-checks.h"

// [over.oper.general], [expr.prim.id], #2738.
namespace operands {
struct Free {};
constexpr int operator co_await(Free) { return 42; }
struct Member {
  constexpr int operator co_await() const { return 21; }
};
}
using operands::Free;
using operands::Member;
template <class T> concept FreeAwait = requires(T value) { operator co_await(value); };
template <class T> concept MemberAwait = requires(T value) { value.operator co_await(); };
static_assert(FreeAwait<Free> && !FreeAwait<int>);
static_assert(MemberAwait<Member> && !MemberAwait<int>);
static_assert(operator co_await(Free{}) == 42);
static_assert(::operands::operator co_await(Free{}) == 42);
static_assert(Member{}.operator co_await() == 21);
static_assert(Member{}.Member::operator co_await() == 21);

int main() {
  ycxx_test::Checks<2> checks;
  auto free = &operands::operator co_await;
  auto member = &Member::operator co_await;
  checks.check("free-pointer", free(Free{}) == 42);
  checks.check("member-pointer", (Member{}.*member)() == 21);
  checks.report();
  return checks.passed() ? 0 : 1;
}
