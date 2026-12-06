// STDOUT-CHECKS: constructor-member-match calculated-match
// P2688R6 §2.1 and the post "Pattern Matching for C++29": value patterns on an enumeration in a
// match selection expression, which a return statement returns.
// FLAGS: -fproposal=p2688r6
// STDOUT: 1 5 10 25
// STDOUT: 41
#include <cstdio>

enum class Coin { Penny, Nickel, Dime, Quarter };

int value_in_cents(Coin coin) {
  return match (coin) {
    case Coin::Penny => 1;
    //   ^^^^^^^^^^^  value pattern
    case Coin::Nickel => 5;
    case Coin::Dime => 10;
    case Coin::Quarter => 25;
  };
}

int main() {
  std::printf("%d %d %d %d\n", value_in_cents(Coin::Penny), value_in_cents(Coin::Nickel), value_in_cents(Coin::Dime),
              value_in_cents(Coin::Quarter));
  int total = match (Coin::Dime) {
    case Coin::Penny or Coin::Nickel => 0;
    case Coin::Dime => 41;
    case _ => -1;
  };
  std::printf("%d\n", total);
}
