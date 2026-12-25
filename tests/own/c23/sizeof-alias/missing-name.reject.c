// N3220 6.5.2p2 and 6.5.4.4p2. An unevaluated operand still needs a declaration.
typedef int Count;

int measure(void) {
    return sizeof(Counter); //! error
}
