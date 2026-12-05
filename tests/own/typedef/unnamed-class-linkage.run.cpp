// [dcl.typedef], [basic.link]: the first alias of the class type supplies the linkage name.
// A pointer alias does not supply it. A later alias names the same class and its same members.
// PEER: unnamed-class-linkage-peer.cpp
#include "unnamed-class-linkage.h"

int main() {
  records::Record record{{2}, records::AnotherName::ready};
  if (records::read(&record) != 42) return 1;
  return records::read_value(record.payload) != 2;
}
