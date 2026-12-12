// [dcl.spec.auto.general], Itanium C++ ABI §5.1.5.2: a function template's leading constrained
// placeholder return type in its symbol, as GCC mode spells it (docs/compatibility.toml,
// constrained-trailing-return-symbol). The peer calls each instantiation by its symbol.
// FLAGS: -fcompat=gcc
// XFAIL: clang Clang spells the placeholder Dk with its concept
// PEER: constrained-leading-return-gcc-peer.cpp
// EXIT: 0
template<class T> concept Integer = __is_same(T, int);
namespace N { template<class T> concept Integral = __is_same(T, int); }
template<class T, class U> concept Same = __is_same(T, U);
template<class T> Integer auto tfree(T) { return 6; }
template<class T> N::Integral auto tqual(T) { return 7; }
template<class T> Same<int> auto targs(T) { return 8; }
struct Owner { template<class T> Integer auto get(T v) const { return v; } };
template Integer auto tfree<double>(double);
template N::Integral auto tqual<char>(char);
template Same<int> auto targs<long>(long);
// An implicit instantiation: a member template's explicit instantiation is not supported yet.
int own_get() { return Owner{}.get(9); }
int peer_sum();
int main() { return peer_sum() == 6 + 7 + 8 + 9 ? 0 : 1; }
