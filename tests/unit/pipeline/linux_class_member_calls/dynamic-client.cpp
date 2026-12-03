#include "dynamic.hpp"

int main() {
  Dynamic dynamic = make_dynamic(3);
  if (dynamic.get() != 3 || take_dynamic(dynamic) != 30) return 1;
  HoldsDynamic holds_dynamic{make_dynamic(4), 5};
  if (take_holds_dynamic(holds_dynamic) != 405) return 2;
  return 0;
}
