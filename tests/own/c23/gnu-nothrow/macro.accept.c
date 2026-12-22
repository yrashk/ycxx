// N3220 4p6 and 6.10.5. An object-like macro supplies the GNU suffix.
#define NO_THROW __attribute__ ((__nothrow__ ))
typedef long Tick;
extern Tick read_clock(void) NO_THROW;
