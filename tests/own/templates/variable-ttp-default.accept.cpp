// [temp.param]: a variable template template parameter can supply a default.
// XFAIL: gcc GCC 16.2 rejects variable template template parameter syntax.
template<class T> inline constexpr int Width = sizeof(T);
template<template<class> auto Value = Width>
constexpr int read() { return Value<char> + Value<int>; }
static_assert(read<>() == sizeof(char) + sizeof(int));
