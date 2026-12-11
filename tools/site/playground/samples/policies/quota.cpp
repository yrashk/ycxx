// ycxx.org/try: YCXX Policies, usage grades. `fetch_rate` costs one request to a rate service,
// and `convert` declares that it makes at most two. It makes three. ycxx counts the calls when it
// checks the program; a GCC build counts them at run time, in the budget, and traps on the third.
//   ycxx cxx -fcheck-policies -fsyntax-only -I/opt/ycxx/include quota.cpp
//   g++ -std=c++26 -I/opt/ycxx/include quota.cpp -o quota && ./quota
// Fix it: drop the third request, or raise both limits to 3.
// The contracts are C++26 annotations ([[=...]]), which GCC skips here (#ifdef __ycxx__).
// expect-policy-error: contract allows at most 2 uses of effect 'Request' per call
// expect-run: trap
// try-targets: host
// try-flags: -I/opt/ycxx/include
// try-actions: policy run compile syntax
#include <cstdio>
#include <ycxx/effects.hpp>
#include <ycxx/effects/runtime.hpp>

namespace fx = ycxx::effects;

struct Request;                                         // the effect: one call to the service
using Quota = fx::budget<Request, 2>;                   // at run time: two requests per budget
using OneRequest = fx::set<fx::at_most<Request, 1>>;    // at check time: the same limits
using TwoRequests = fx::set<fx::at_most<Request, 2>>;

// The adapter that talks to the service. Trusted: YCXX takes its declared cost as given.
#ifdef __ycxx__
[[=fx::trusted_contract<OneRequest>{}]]
#endif
int fetch_rate(Quota& quota, int currency) noexcept {
  quota.spend();
  return 100 + 7 * currency;  // a stand-in for the service's answer
}

// Verified: YCXX adds up the declared costs of the calls in its body.
#ifdef __ycxx__
[[=fx::contract<TwoRequests>{}]]
#endif
int convert(Quota& quota, int amount, int from, int to) noexcept {
  const int buy = fetch_rate(quota, from);
  const int sell = fetch_rate(quota, to);
  const int again = fetch_rate(quota, from);  // a third request, to double-check: over the limit
  return amount * buy / sell + (again - buy);
}

int main() {
  Quota quota;
  std::printf("converting 100 from currency 1 to currency 2...\n");
  std::fflush(stdout);
  std::printf("100 is %d\n", convert(quota, 100, 1, 2));
  return 0;
}
