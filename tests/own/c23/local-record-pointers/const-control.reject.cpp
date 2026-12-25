// [dcl.init]. Unlike C, C++ requires an initializer for a const pointer object.
struct Entry;
int measure() {
    struct Entry *const fixed; //! error
    return 0;
}
