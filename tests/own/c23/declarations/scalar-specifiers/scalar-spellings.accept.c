#define MATCHES(expression, type) _Generic((expression), type: 1, default: 0)

static_assert(MATCHES((char)0, char));
static_assert(!MATCHES((char)0, signed char));
static_assert(!MATCHES((char)0, unsigned char));
static_assert(MATCHES((char signed)0, signed char));
static_assert(MATCHES((char unsigned)0, unsigned char));

static_assert(MATCHES((int signed short)0, short));
static_assert(MATCHES((int short unsigned)0, unsigned short));
static_assert(MATCHES((signed)0, int));
static_assert(MATCHES((int unsigned)0, unsigned int));
static_assert(MATCHES((int long signed)0, long));
static_assert(MATCHES((long int unsigned)0, unsigned long));
static_assert(MATCHES((long signed int long)0, long long));
static_assert(MATCHES((long unsigned int long)0, unsigned long long));

static_assert(MATCHES((float)0, float));
static_assert(MATCHES((double)0, double));
static_assert(MATCHES((double long)0, long double));
static_assert(!MATCHES((double long)0, double));
static_assert(MATCHES((bool)0, _Bool));

void do_nothing(void);
static_assert(MATCHES(&do_nothing, void (*)(void)));
