// P2688R6 §2.1, §11: every enumerator is a required state of a match selection on an enumeration.
// FLAGS: -fproposal=p2688r6
// XFAIL: ycxx the static check is compiled out under ycxx (#1924)
// XFAIL: clang listing the enumerators needs reflection, which Clang 23 lacks
enum class Coin { Penny, Nickel, Dime, Quarter };

int value_in_cents(Coin coin) {
  return match (coin) { //! error
    case Coin::Penny => 1;
    case Coin::Nickel => 5;
    case Coin::Dime => 10;
  };
}
