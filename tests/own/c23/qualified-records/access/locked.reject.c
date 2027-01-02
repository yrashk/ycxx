// N3096 5.1.2.3, 6.7.3 and 6.5.16. Volatile access preserves const.
struct Meter { int value; };
extern volatile const struct Meter locked;
const volatile struct Meter locked;
void bad(void)
{
    locked.value = 19;
}
//! error[ycxx]@7:12
//! error[gcc]@7:18
//! error[clang]@7:18
