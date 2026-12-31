// [dcl.link] and [dcl.fct]. Both declarations name the same C function.
extern "C" {
typedef int (*Transform)(int);
int apply(Transform, int);
int apply(int (*fn)(unsigned int), int value) { //! error:5
    return fn(value);
}
}
