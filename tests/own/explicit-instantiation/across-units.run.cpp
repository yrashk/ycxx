// CHECKS: free-function-definition class-member-definition peer-instantiation
#include "../coverage-checks.h"
// PEER: across-units-peer.cpp
// #2394: an explicit instantiation declaration leaves a non-inline specialization to the unit
// with its definition ([temp.inst]/1, [temp.explicit]/12), and an explicit instantiation
// definition emits it for other units. The peer's templates return different values on
// purpose, an ODR violation that only shows which unit's copy a call reaches.
// EXIT: 0
template <class T> int which(T) { return 1; }
extern template int which<int>(int);

template <class T> struct Box { int which(); };
template <class T> int Box<T>::which() { return 1; }
extern template int Box<int>::which();

// Defined here, used by the peer through its declaration.
template <class T> int made(T v) { return int(v) * 3; }
template int made<int>(int);
template <class T> struct Made { int get(); };
template <class T> int Made<T>::get() { return int(sizeof(T)) + 10; }
template int Made<long>::get();

extern "C" int peer_check();

using Coverage = ycxx_test::Checks<3>;

int exercise(Coverage& checks) {
  Box<int> b;
  if (checks.fail_if("free-function-definition", which(0) != 2))
    return 1;
  if (checks.fail_if("class-member-definition", b.which() != 2))
    return 2;
  const int final_status = peer_check();
  checks.check("peer-instantiation", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
