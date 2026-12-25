// N3096 6.5.2.2 and 6.8.3. The GNU noreturn call is a full expression.
// PEER: provider.cpp
// EXIT: 73
extern void terminate_void(int status) __attribute__((noreturn));
extern void terminate_void(int);
int main(void) {
    terminate_void(73);
    return 1;
}
