// N3220 6.5.3.5 and 6.7.4.1. Postfix increment requires a modifiable lvalue.
int bad(void) {
    const volatile int slot = 17;
    return slot++; //! error:16
}
