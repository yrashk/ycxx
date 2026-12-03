// Declarations shared by binary128.cpp, which ycxx compiles, and binary128_peer.cpp, which GCC
// compiles: AArch64 Linux's binary128 long double across calls (AAPCS64: in Q registers).
struct L2 { long double a, b; };

long double peer_add(long double a, long double b);
long double peer_mix(int i, long double a, double d, long double b);
long double peer_stacked(long double a, long double b, long double c, long double d, long double e, long double f,
                         long double g, long double h, long double i, long double j);
long double peer_hfa(L2 v);
L2 peer_make_hfa(long double x);
extern "C" long double peer_vsum(int n, ...);
int peer_calls_back();
// Full 113-bit significands, which only a whole Q register carries.
bool peer_is_third(long double v);
long double peer_third(long double v);
L2 peer_thirds(long double v);

long double ycxx_add(long double a, long double b);
long double ycxx_stacked(long double a, long double b, long double c, long double d, long double e, long double f,
                         long double g, long double h, long double i, long double j);
long double ycxx_hfa(L2 v);
L2 ycxx_make_hfa(long double x);
extern "C" long double ycxx_vsum(int n, ...);
bool ycxx_is_third(long double v);
long double ycxx_third(long double v);
