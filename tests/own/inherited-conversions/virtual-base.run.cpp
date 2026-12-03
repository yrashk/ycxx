// [class.conv.fct]/9, [class.member.lookup]/6, [class.mi]/4: a conversion function of a virtual
// base is found once however many paths reach it, and one declared in a class on one path
// dominates the virtual base's. The call's object is the virtual base subobject (#1891), shaped
// like basic_ios under basic_istream, basic_ostream and basic_iostream.
// PEER: virtual-base-peer.cpp
// EXIT: 0
#include "virtual-base-peer.h"
int main() {
  I& i = make_i();
  if (!i) return 1;
  IO& io = make_io();
  if (!io) return 2;
  io.v = 0;
  if (io) return 3;
  int n = io;
  if (n != 0) return 4;
  D& d = make_d();
  int m = d;
  if (m != 40) return 5;
  if (!d) return 6;
  return 0;
}
