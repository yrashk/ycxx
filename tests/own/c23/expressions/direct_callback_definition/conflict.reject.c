// N3220 6.7.1 and 6.7.7.4. The nested parameter type changes across declarations.
typedef int (*Transform)(int);
int apply(Transform, int);
int apply(int (*fn)(unsigned int), int value) { //! error:5
    return fn(value);
}
