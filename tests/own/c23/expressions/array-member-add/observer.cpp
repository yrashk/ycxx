#include "block.h"
extern "C" {
int inspect(Block *);
int local(int, int);
int advance(Block *, int, int, int);
}
#include "check.h"
