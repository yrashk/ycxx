// XFAIL: clang,gcc The host compilers accept packed here. ycxx applies only a lone trailing aligned.
struct Packed { char c; int i; } __attribute__((aligned(4), packed)); //! error
