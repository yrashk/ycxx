// N3220 6.7.1p4 and 6.7.7.2p2. The pointer loses its const qualifier.
typedef int (*const Read)(int);
typedef int (*Read)(int); //! error:15
