module;
#include "temp.dep.candidate-4.bar.h"        // imports header unit "bar.h"
export module C2;
import B;
export template<typename T>
void j(T t) {
  g(bar{ }, t);        //! error[clang]: definition of bar needs a direct import
}
