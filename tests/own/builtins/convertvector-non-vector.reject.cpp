// `__builtin_convertvector(e, T)` needs a GNU vector operand and a vector destination type of the
// same element count. ycxx has no vector types yet (#2800), so a known type on either side is an
// error. Clang also says so in a template's definition, as ycxx does in spec and Clang modes; GCC
// waits for an instantiation, as ycxx's -fcompat=gcc does (docs/compatibility.toml,
// convertvector-template-definition).
int scalar(int x) {
  return __builtin_convertvector(x, int); //! error
}

struct Pair { float a, b; };
Pair record(Pair p) {
  return __builtin_convertvector(p, Pair); //! error
}

template<class T, class U>
U converted(T x) {
  return __builtin_convertvector(x, U); //! error
}
long instantiated = converted<int, long>(3);

template<class C>
C known_operand(C x) {
  long w = x;
  return __builtin_convertvector(w, C); //! error[clang] //! error[ycxx]
}

template<class C>
long known_destination(C x) {
  return __builtin_convertvector(x, long); //! error[clang] //! error[ycxx]
}

template<class C>
C discarded(C x) {
  if constexpr (sizeof(C) == 100) {
    long w = 1;
    return __builtin_convertvector(w, C); //! error[clang] //! error[ycxx]
  }
  return x;
}
int kept = discarded(1);
