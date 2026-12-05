module;
#include "module.interface-2.b.h"
export module M;
import "module.interface-2.c.h";
import X;
export using ::f, ::g, ::h;     // OK
struct S;
export using ::S;               //! error: S has module linkage
namespace N {
  export int h();
  static int h(int);            // #1
}
export using N::h;              //! error: #1 has internal linkage
