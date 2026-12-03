#include "template_move.hpp"

int main() {
  if (take_holds_forwarding(make_holds_forwarding(4), 2) != 42) return 1;
  HoldsForwarding h = make_holds_forwarding(5);
  if (take_holds_forwarding(h, 1) != 51 || h.f.v != 5) return 2;
  if (take_nested_forwarding(make_nested_forwarding(6)) != 603) return 3;
  if (take_derived_forwarding(DerivedForwarding(7), 1) != 71) return 4;
  if (take_forwarding_pair(make_forwarding_pair(1)) != 12) return 5;
  return 0;
}
