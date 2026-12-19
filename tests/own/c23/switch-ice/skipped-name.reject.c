// N3220 §§6.5.2, 6.5.16. The skipped operand still needs a declaration.
void check(int n) {
    switch (n) {
    case 1 ? 2 : missing: break; //! error@4:18
    }
}
