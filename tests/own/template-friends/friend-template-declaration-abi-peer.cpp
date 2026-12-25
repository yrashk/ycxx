// The definitions friend-template-declaration-abi.run.cpp calls (#1765).
#include "friend-template-declaration-abi-peer.h"

template <Small U>
int get(const M<U>& m) { return m.x; }
template <Small... Us>
int sum(const M<Us>&... ms) { return (0 + ... + ms.x); }

template int get(const M<int>&);
template int sum(const M<int>&, const M<char>&);
