import "./cpp.import-1.a.h";   // point of definition of #1, #2, and #3, point of undefinition of #1 in "b.h"
#define X 456   // OK, #1 is not active
#define Y 6     //! error: #2 is active
// PP-EXPECT: import "./cpp.import-1.a.h";
