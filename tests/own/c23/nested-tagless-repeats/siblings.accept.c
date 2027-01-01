// N3096 6.2.7. Both branches consist entirely of anonymous children.
struct S {
    union { struct { int x; }; };
    union { struct { int y; }; };
};
struct S {
    union { struct { int x; }; };
    union { struct { int y; }; };
};
