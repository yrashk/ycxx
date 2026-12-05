module;
#include "temp.dep.candidate-1.X.h"
export module M2;
import M1;
void h(Q::X x) {
   g(x);                // OK
}
