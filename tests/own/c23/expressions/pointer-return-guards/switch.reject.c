// N3096 §6.8.4.2p1. A switch condition requires an integer.
void invalid(int *p) {
    switch (p) { default: break; } //! error
}
