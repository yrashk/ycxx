// N3220 6.7.1p4 and 6.7.7.2p2. Adding volatile changes the pointer type.
typedef int (*Read)(int);
typedef int (*volatile Read)(int); //! error:24
