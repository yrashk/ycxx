import "./cpp.import-1.a.h";   // point of definition of #1, #2, and #3, point of undefinition of #1 in "e.h"
import "./cpp.import-1.d.h";   // point of definition of #4 and #5 in "e.h"
int a = Y;      // OK, active macro definitions #2 and #4 are valid redefinitions
int c = Z;      //! error[gcc] //! error[ycxx]: active macro definitions #3 and #5 are not valid redefinitions of Z
// PP-EXPECT: import "./cpp.import-1.a.h";
// PP-EXPECT: import "./cpp.import-1.d.h";
// PP-EXPECT: int a = 45;
// PP-EXPECT: int c = Z;
// PP-EXPECT[clang]: import "./cpp.import-1.a.h";
// PP-EXPECT[clang]: import "./cpp.import-1.d.h";
// PP-EXPECT[clang]: int a = 45;
// PP-EXPECT[clang]: int c = a;
