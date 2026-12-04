// #1893 [dcl.type.decltype], [temp.mem], Itanium C++ ABI §5.1.5.8, §5.1.6
// A member function template's specialization encodes its trailing `decltype` as written, in its
// class: `N 1W 1g I…E E DT cl 1h fp_ E E`. In a class template specialization, the class's own
// arguments are substituted into the operand (`cv i _`, `tl i E`) and the member's are not. The
// peer, compiled by the oracle, calls these specializations by name.
// PEER: member-symbols-peer.cpp
long h(const char* s) { return s[1] == 'b' ? 2 : 3; }
int h(int i) { return i + 1; }

struct W {
  template <class A> auto g(A a) -> decltype(h(a)) { return h(a); }
  template <class A> static auto s(A a) -> decltype(h(a)) { return h(a); }
};

template <class K> struct Box {
  K k;
  template <class A> auto sum(A a) -> decltype(h(a) + K()) { return h(a) + k; }
  template <class A> auto braced(A a) -> decltype(h(a) + K{}) { return h(a) + k; }
};

long peer();

int main() {
  W w;
  if (w.g("ab") != 2 || W::s(1) != 2) return 1;
  Box<int> b{5};
  if (b.sum(1) != 7 || b.braced(2) != 8) return 2;
  return peer() == 2 + 2 + 7 + 8 ? 0 : 3;
}
