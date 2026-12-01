// The part of P2688R6 that ycxx's own front end compiles today (docs/design/p2688-match.md):
// value, bare-name, declaration, wildcard and or-patterns, guards, selection statements and
// expressions, single-pattern tests and pattern conditions.
// FLAGS: -fproposal=p2688r6
enum class Coin { Penny, Nickel, Dime, Quarter };
constexpr int seven = 7;

int value_in_cents(Coin coin) {
  return match (coin) {
    case Coin::Penny => 1;
    case Coin::Nickel or Coin::Dime => 5;
    case _ => 25;
  };
}

int classify(int roll) {
  int result = 0;
  match (roll) {
    case 3 => result = 1;
    case seven => {
      result = 2;
    }
    case int other if (other > 10) => result = other;
    case int other => result = -other;
  }
  return result;
}

int conditions(int value) {
  int total = match (value) {
    case 0 => 0;
    case int n => n + 1;
  };
  if (case int n = value && n > 2) total += n;
  for (int i = 0; case int v = i && v < 3; ++i) total += v;
  return total + (match(value, case 1 or 2) ? 100 : 0);
}

int main() { return value_in_cents(Coin::Dime) + classify(3) + conditions(1) == 0 ? 1 : 0; }
