// N3096 6.2.1p7. The scalar typedef is not yet visible in sizeof.
typedef unsigned char Row[sizeof(Unit)]; //! error:34
typedef int Unit;
