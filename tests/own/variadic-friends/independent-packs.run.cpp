// [class.friend]/3, [temp.variadic]. Two friend expansions may have different lengths.
// XFAIL: ycxx does not support variadic friend declarations (#259).
template<class...> struct Group {};
template<class Outer, class Direct> class Ledger;
template<class... Outer, class... Direct>
class Ledger<Group<Outer...>, Group<Direct...>> {
  friend Outer::Viewer..., Direct...;
  int credits = 18;
  int debits = 5;
};

struct Host { struct Viewer; };
struct Credits;
struct Debits;
using SharedLedger = Ledger<Group<Host>, Group<Credits, Debits>>;
struct Host::Viewer {
  static int balance(const SharedLedger& ledger) { return ledger.credits - ledger.debits; }
};
struct Credits {
  static void add(SharedLedger& ledger) { ledger.credits += 3; }
};
struct Debits {
  static void add(SharedLedger& ledger) { ledger.debits += 2; }
};

int main() {
  SharedLedger ledger;
  Credits::add(ledger);
  Debits::add(ledger);
  return Host::Viewer::balance(ledger) != 14;
}
