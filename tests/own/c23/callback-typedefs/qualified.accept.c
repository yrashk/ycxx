// N3220 6.7.1p4 and 6.7.7.2p1-2. Both qualifiers apply to the pointer in either order.
typedef int (*const volatile Read)(int index);
typedef int (*volatile const Read)(int);
