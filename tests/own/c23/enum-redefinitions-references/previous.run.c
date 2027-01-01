// N3096 6.2.1 and 6.7.2.3p8. C on the right names the earlier declaration.
// EXIT: 0
enum R { C = 7 };
enum R { C = C };

int main(void) { return C != 7; }
