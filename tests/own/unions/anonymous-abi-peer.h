// The classes anonymous-abi.run.cpp and its Clang peer share (#1747).
struct S {
  char c;
  union { int i; char b[7]; };
  short s;
};
template <class C> struct T {
  C* p;
  unsigned long size;
  union { unsigned long cap_; C buf_[16]; };
};
int peer_read(const S& x);
void peer_write(S& x, int i, short s);
unsigned long peer_cap(const T<char>& t);
void peer_fill(T<char>& t);
