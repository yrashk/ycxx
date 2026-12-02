// Declarations shared by mixed.cpp, which ycxx compiles, and peer.cpp, which GCC compiles.
struct Pair { long a, b; };
struct Big { long a, b, c; };
struct Floats { float x, y, z; };
struct Empty {};

long peer_stacked(long a, long b, long c, long d, long e, long f, long g, long h, char i, short j, int k, long l);
double peer_floating(double a, float b, double c, float d, double e, float f, double g, float h, double i, float j);
__int128 peer_wide(int a, __int128 b);
long peer_pair(Pair p);
Pair peer_make_pair(long a, long b);
long peer_big(Big b);
Big peer_make_big(long x);
float peer_floats(Floats f);
int peer_empty(Empty e, int x);
extern "C" int peer_sum(int n, ...);
extern "C" long peer_vsum(int n, __builtin_va_list ap);
extern int peer_global;
extern const char peer_text[];
extern long peer_table[4];
long peer_calls_back();

// Defined by ycxx, called by the peer.
long ycxx_stacked(long a, long b, long c, long d, long e, long f, long g, long h, char i, short j, int k, long l);
__int128 ycxx_wide(int a, __int128 b);
long ycxx_pair(Pair p);
Big ycxx_make_big(long x);
float ycxx_floats(Floats f);
int ycxx_empty(Empty e, int x);
extern "C" double ycxx_sum(int n, ...);
extern "C" long ycxx_forward(int n, ...);
extern int ycxx_global;
