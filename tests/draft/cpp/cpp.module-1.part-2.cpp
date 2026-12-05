module;
#include "cpp.module-1.common.h"

export module M MOD_ATTR ;      // OK
// PP-EXPECT: module;
// PP-EXPECT: export module M [[vendor::shiny_module]];
