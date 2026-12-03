// ycxx build links freestanding programs: no C library, so the answer is the exit status.
#include <roman.h>

int main(int argc, char** argv) {
  const char* numeral = argc > 1 ? argv[1] : "XLII";
  return roman::parse(numeral);  // 0 when it is not a numeral; statuses wrap at 256
}
