#include "virtual-base-peer.h"
I::I() {}
O::O() {}
IO::IO() {}
L::L() {}
D::D() {}
I& make_i() { static I v; return v; }
IO& make_io() { static IO v; return v; }
D& make_d() { static D v; return v; }
