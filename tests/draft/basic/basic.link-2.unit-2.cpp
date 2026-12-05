module;
#include "basic.link-2.decls.h"
export module M;
export using ::f;   // OK, does not declare an entity, exports #1
int g();            //! error: corresponds to #2, but attached to M
export int h();     // #3
export int k();     // #4
