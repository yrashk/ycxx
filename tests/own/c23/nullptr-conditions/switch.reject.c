// N3096 6.8.4.2. A switch requires an integer controlling expression.
int inspect(void) {
    switch (nullptr) { //! error
        case 0: return 1;
    }
    return 0;
}
