module;
#include "temp.dep.candidate-3.X.h"
export module M;
import F;
void g(X x) {
  f(x);             // OK, instantiates f from F,
                    // operator+ is visible in instantiation context
}
