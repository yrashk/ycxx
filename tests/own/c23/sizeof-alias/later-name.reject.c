// N3220 6.2.1p7 and 6.5.2p2. A later typedef cannot supply a visible declaration.
int measure(void) {
    return sizeof(Later); //! error
}

typedef int Later;
