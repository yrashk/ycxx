// N3096 6.5.2.3p8 Example 2, 6.5.3.2 and 6.5.1.1.
// EXIT: 0
struct Gauge { int count; const int limit; };
typedef struct Gauge Scale;
struct Gauge plain;
const Scale frozen;
volatile struct Gauge changing;

static_assert(_Generic(&plain.count, int *: 1, default: 0));
static_assert(_Generic(&plain.limit, const int *: 1, default: 0));
static_assert(_Generic(&frozen.count, const int *: 1, default: 0));
static_assert(_Generic(&frozen.limit, const int *: 1, default: 0));
static_assert(_Generic(&changing.count, volatile int *: 1, default: 0));
static_assert(_Generic(&changing.limit, const volatile int *: 1, default: 0));

int main(void) { return 0; }
