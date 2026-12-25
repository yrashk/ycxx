// N3096 6.5.1. A declaration below the call is not visible yet.
int check(void) {
    return (later)(3); //! error:13
}

int later(int x);
