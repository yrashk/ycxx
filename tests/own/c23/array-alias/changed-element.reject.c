// N3096 6.7p3 and 6.7.6.2p6. Equal extents but different element types.
typedef unsigned int Row[5];
typedef int Row[5]; //! error:13
