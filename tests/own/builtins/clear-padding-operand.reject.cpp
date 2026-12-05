// #328: `__builtin_clear_padding` takes one pointer to a complete, non-const, trivially copyable
// object. GCC 16.2 and Clang 23.1.5 reject each call below.
struct S { int a; char c; };
struct Incomplete;
struct Copying { int a; Copying(const Copying&); };

void const_pointee(const S* p) { __builtin_clear_padding(p); } //! error
void not_pointer(S s) { __builtin_clear_padding(s); } //! error
void void_pointee(void* p) { __builtin_clear_padding(p); } //! error
void incomplete(Incomplete* p) { __builtin_clear_padding(p); } //! error
void nontrivial(Copying* p) { __builtin_clear_padding(p); } //! error
void no_argument() { __builtin_clear_padding(); } //! error
void two_arguments(S* p) { __builtin_clear_padding(p, p); } //! error
