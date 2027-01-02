// N3096 6.5.1.1p3. No definition is supplied for either object.
// EXIT: 0
union Port { int data; volatile int signal; };
typedef union Port Channel;
extern const Channel input;
extern const volatile union Port output;

static_assert(_Generic(&input.data, const int *: 1, default: 0));
static_assert(_Generic(&input.signal, const volatile int *: 1, default: 0));
static_assert(_Generic(&output.data, volatile const int *: 1, default: 0));

int main(void) { return 0; }
