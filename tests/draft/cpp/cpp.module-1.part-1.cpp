module;
#include "cpp.module-1.rejected.h"

export module foo DOT_BAR;      //! error[clang] //! error[ycxx]: expansion of DOT_BAR; does not begin with ; or [
// PP-EXPECT: module;
// PP-EXPECT: export module foo .bar;
