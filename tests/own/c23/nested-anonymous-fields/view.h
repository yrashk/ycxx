struct View {
    union {
        struct { int i; int j; };
        struct { long k; long l; } w;
    };
    int m;
};
