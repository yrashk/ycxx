// #2648: each element of a value pattern's expansion in a body is converted to its parameter's
// type when the body is instantiated ([temp.arg.nontype]), and a pattern must name a pack
// ([temp.variadic]/5).
template <unsigned char... Vs> struct small {};
template <int... Js> void narrowing() { small<Js * 100 ...> s; } //! error
template void narrowing<1, 2, 3>();
template <int... Js> void no_pack() { small<2 * 3 ...> s; } //! error
int main() {}
