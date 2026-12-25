// N3096 6.2.1p7. The enumerator is not yet visible in its own initializer.
enum { Current = Current + 1 }; //! error:18
