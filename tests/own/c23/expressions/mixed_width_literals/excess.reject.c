// N3096 6.7.10. Tail padding does not provide a positional destination.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(void) {
    return (struct Meter){.letter = 69, 7}.letter; //! error:41
}
