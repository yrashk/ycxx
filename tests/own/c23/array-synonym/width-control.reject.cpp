// [dcl.typedef]. Reusing a name for a different bound is invalid.
typedef int Row[2];
typedef int Pair[3];
typedef Row Pair; //! error
