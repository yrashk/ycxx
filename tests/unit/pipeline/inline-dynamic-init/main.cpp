#include "shared.hpp"

static int calls = 0;
int next() { return ++calls; }

// Each initializer ran once: five calls in all. The inline variables are ordered among themselves
// ([basic.start.dynamic]/3); the template specializations' initialization is unordered.
int main() {
  if (calls != 5) return 1;
  const int counted = object.value / 10;
  if (object.value % 10 != 0 || !(scalar < counted && counted < Holder::member)) return 2;
  if (later != scalar + object.value + Holder::member) return 3;
  const int seen = 1 << scalar | 1 << counted | 1 << Holder::member | 1 << per_type<long> | 1 << Box<int>::count;
  if (seen != 0b111110) return 4;
  // One object of each: the peer unit's reads see this unit's.
  if (peer_address() != &object) return 5;
  return peer() == later + per_type<long> + Box<int>::count ? 0 : 6;
}
