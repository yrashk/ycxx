// ycxx.org/try: YCXX Policies, ownership. A Payment is linear: every path must capture or refund
// it. `checkout` forgets the refund on one path. ycxx finds that path when it checks the program;
// a GCC build finds it only when that path runs, and then traps.
//   ycxx cxx -fcheck-policies -fsyntax-only -I/opt/ycxx/include payment.cpp
//   g++ -std=c++26 -I/opt/ycxx/include payment.cpp -o payment && ./payment
// Fix it: refund the payment before `return Outcome::rejected;`, then check and run again.
// The headers are the YCXX Policies package (packages/ycxx-policies), plain C++20 that GCC and
// Clang build too: with them, the policy is a run-time guard.
// expect-policy-error: may leave its scope without being consumed
// expect-run: trap
// try-targets: host
// try-flags: -I/opt/ycxx/include
// try-actions: policy run compile syntax
#include <cstdio>
#include <ycxx/ownership.hpp>
#include <ycxx/ownership/runtime.hpp>

namespace own = ycxx::ownership;

struct Payment {
  own::linear_state state;  // the run-time guard: destroying it while live traps
};

Payment authorize() noexcept { return Payment{}; }
void capture(Payment&& p) noexcept { p.state.consume(); }
void refund(Payment&& p) noexcept { p.state.consume(); }

// The policy: Payment is linear, authorize creates one, capture and refund consume it.
using Rules = own::use_policy<own::linear<Payment>, own::move_transfers<Payment>,
                              own::creates<decltype(&authorize), &authorize>,
                              own::consumes<decltype(&capture), &capture>,
                              own::consumes<decltype(&refund), &refund>>;

enum class Outcome { captured, refunded, rejected };

Outcome checkout(int cents, int in_stock) {
  auto payment = authorize();
  if (in_stock == 0) return Outcome::rejected;  // the bug: neither captured nor refunded
  if (cents > 10000) {
    refund(static_cast<Payment&&>(payment));
    return Outcome::refunded;
  }
  capture(static_cast<Payment&&>(payment));
  return Outcome::captured;
}

int main() {
  const char* names[] = {"captured", "refunded (over the limit)", "rejected (out of stock)"};
  struct Order {
    int cents, in_stock;
  };
  const Order orders[] = {{1999, 3}, {25000, 1}, {500, 0}};
  for (const Order& order : orders) {
    std::printf("order of %d cents: ", order.cents);
    std::fflush(stdout);
    std::printf("%s\n", names[static_cast<int>(checkout(order.cents, order.in_stock))]);
  }
  return 0;
}
