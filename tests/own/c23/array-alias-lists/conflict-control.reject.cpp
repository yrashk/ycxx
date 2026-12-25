// [dcl.typedef]. The array types have incompatible bounds.
typedef int Row[2];
typedef int Item, Row[3]; //! error
