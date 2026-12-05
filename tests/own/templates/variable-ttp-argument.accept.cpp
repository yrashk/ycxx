// [temp.param], [temp.arg.template]: a variable template can be supplied by name.
// XFAIL: gcc GCC 16.2 rejects variable template template parameter syntax.
template<class T> inline constexpr int Width = sizeof(T);
template<template<class> auto Value> constexpr int read_width() { return Value<int>; }
static_assert(read_width<Width>() == sizeof(int));
