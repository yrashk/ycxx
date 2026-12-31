// N3096 6.5.3. The parenthesized operand requires a closing delimiter.
unsigned long bad(void) {
    return alignof(long; //! error:24
}
//! error[gcc]@3:25
