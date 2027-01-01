// N3096 6.2.7. Two distinct enum parameters meet before an integer declaration.
enum First { Low = -3 };
enum Other { High = -7 };
int trace(enum First);
int trace(enum Other n) { return n; } //! error:5
