extern "C" {
#include "inspect.h"
}
int main() { return exchange(2) || exchange(0) || exchange(1); }
