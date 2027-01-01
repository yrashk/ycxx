// [over.load]. The return type alone cannot distinguish overloads.
enum First { Low = -3 };
enum First trace(int);
int trace(int n) { return n; } //! error
