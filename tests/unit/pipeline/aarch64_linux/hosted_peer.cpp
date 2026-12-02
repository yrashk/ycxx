// A GCC peer in a hosted link: it calls the C library and ycxx's code.
#include <cstdio>
int ycxx_value();
int peer_print() { return std::printf("peer %d\n", ycxx_value()) > 0 ? 0 : 1; }
