// [basic.lookup.general] After two declarations, neither is selected by unqualified lookup.
int read() {
    int _ = 1;
    int _ = 2;
    return _; //! error
}

void capture() {
    int _ = 1;
    auto _ = 2;
    auto lambda = [_] {}; //! error
}

void local_class() {
    int _ = 1;
    int _ = 2;
    struct Local {
        int read() { return _; } //! error
    };
}

void static_redeclares() {
    int _ = 1;
    static int _ = 2; //! error
}

void ordinary_redeclaration() {
    int value = 1;
    int value = 2; //! error
}
