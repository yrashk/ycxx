#include "unique.h"
void unique_bump();
int main() {
  ++unique_counter();
  ++unique_inline;
  ++Unique<int>::value;
  unique_bump();
  return unique_counter() == 2 && unique_inline == 2 && Unique<int>::value == 2 ? 0 : 1;
}
