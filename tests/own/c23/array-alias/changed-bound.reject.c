// N3096 6.7p3 and 6.7.6.2p6. Equal element types but different extents.
typedef int Row[2 + 3];
typedef int Row[6U]; //! error:13
