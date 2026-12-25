// N3220 §6.8.5.3p3,5. Both expressions convert to UINT_MAX - 1.
void check(unsigned n) {
    switch (n) {
    case 2 - 4: break;
    case ~1u: break; //! error
    }
}
