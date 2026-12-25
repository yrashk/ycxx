// N3096 6.5.2.2 and 6.8.6.4. The GNU noreturn provider exits with its argument.
// PEER: provider.cpp
// EXIT: 73
extern int terminate_int(int status) __attribute__((__noreturn__()));
extern int terminate_int(int);
int main(void) { return terminate_int(73); }
