// N3096 6.2.7. The compatible integer is not a declaration of either enum tag.
enum First { Low = -3 };
enum Other { High = -7 };
enum First trace(int n) { return n; }
enum Other trace(int); //! error:12
