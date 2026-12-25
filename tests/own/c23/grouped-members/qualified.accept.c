// N3096 6.7.6.1. The member pointer and the result pointee have independent qualifiers.
struct Hooks {
    const char *(*const describe)(int);
    void (*volatile finish)(void);
};
