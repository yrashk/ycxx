module;
#include "module.interface-1.a.h"                  // error: declaration of x is not in the
                                // purview of a module interface unit
export module M;
export namespace {}             // error: namespace has internal linkage //! error
namespace {
  export int a2;                // error: export of name with internal linkage //! error
}
export static int b;            // error: b explicitly declared static //! error
export int f();                 // OK
export namespace N { }          // OK
export using namespace N;       // OK
