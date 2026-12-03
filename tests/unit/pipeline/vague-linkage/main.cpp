// One unit of the vague-linkage fixture (shared.hpp); peer.cpp is the other.
#include "shared.hpp"

static int calls = 0;
int bump() { return ++calls * 10; }
Addresses peer();
int peer_counted();

int main() {
  const Addresses mine = collect(), theirs = peer();
  for (int i = 0; i < 9; ++i)
    if (mine.object[i] != theirs.object[i]) return 10 + i;
  for (int i = 0; i < 2; ++i)
    if (mine.function[i] != theirs.function[i]) return 20 + i;
  if (mine.counted != theirs.counted) return 22;
  if (mine.closure != theirs.closure) return 23;
  if (mine.value != 22 || theirs.value != 22) return 2;
  if (calls != 1 || counted() != 10) return 3;  // one initialization
  ++counted();
  if (peer_counted() != 11 || calls != 1) return 4;
  return 0;
}
