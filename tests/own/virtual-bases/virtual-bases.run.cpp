// CHECKS: read via-os-121 via-os-721 d-state via-ptr-nonnull bx-state sizeof-ios alignof-ios
#include "../coverage-checks.h"
// #310 [class.mi], Itanium C++ ABI §2.4, §2.5.2: a diamond of class templates shaped like
// basic_ios, basic_istream, basic_ostream and basic_iostream, built by a Clang object. Code
// compiled by ycxx finds the shared virtual base through each subobject's table, from complete
// objects, base subobjects at nonzero offsets and pointers, null included; and the classes have
// Clang's sizes. Constructing these classes natively is #1780.
// PEER: virtual-bases-peer.cpp
// EXIT: 0
#include "virtual-bases-peer.h"
template <class T> int read(Ios<T>& b) { return b.rdstate() * 100 + int(b.flags) * 10 + (b.get_fill() == 'x'); }
template <class T> int via_os(Os<T>& o) { return read(o) + o.width + int(o.flags); }
int via_ptr(Is<char>* p) {
  Ios<char>* b = p;
  return b ? b->state : -1;
}
using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  IOs<char>& d = make_ios();
  Os<char>& o = make_os();
  X& x = make_x();
  int r = 0;
  if (checks.fail_if("read", bool(read<char>(d) != 121))) r |= 1;           // through the shared virtual base
  if (checks.fail_if("via-os-121", bool(via_os<char>(d) != 121 + 5 + 2))) r |= 2;  // through the Os subobject's table
  if (checks.fail_if("via-os-721", bool(via_os<char>(o) != 721 + 5 + 2))) r |= 4;  // a complete Os
  if (checks.fail_if("d-state", bool(d.state != 1 || d.gcount != 11 || d.width != 5 || d.both != 13 || d.fill != 'x'))) r |= 8;
  if (checks.fail_if("via-ptr-nonnull", bool(via_ptr(&d) != 1 || via_ptr(nullptr) != -1))) r |= 16;
  Ios<char>& bx = x;
  if (checks.fail_if("bx-state", bool(bx.state != 7 || x.x != 21 || x.fill != 'x' || peer_offset(x) != offset_of_virtual(x)))) r |= 32;
  if (checks.fail_if("sizeof-ios", bool(sizeof(IOs<char>) != peer_size_ios() || sizeof(Os<char>) != peer_size_os() || sizeof(X) != peer_size_x()))) r |= 64;
  if (checks.fail_if("alignof-ios", bool(alignof(IOs<char>) != 8 || alignof(X) != 8))) r |= 128;
  return r;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
