// N3096 6.2.1. The first parameter hides the typedef until this prototype ends.
typedef int Code;
struct Handler {
    int marker;
    int (*run)(int Code, Code next); //! error:26
    int state;
};
