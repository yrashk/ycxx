#include "unique.h"
void unique_bump() {
  ++unique_counter();
  ++unique_inline;
  ++Unique<int>::value;
}
