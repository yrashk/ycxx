// [dcl.enum]. A distinct enumerator can use the earlier constant in its initializer.
// EXIT: 0
enum R { C = 7, Copy = C, End };
int main() { return Copy != 7 || End != 8; }
