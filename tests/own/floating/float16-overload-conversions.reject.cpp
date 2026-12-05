// #351: `_Float16` to float and to double are both floating-point conversions, neither between
// types of equal conversion rank ([conv.rank], [over.ics.rank]), so GCC and Clang find the call
// ambiguous. ycxx rejects it too, but because it has no conversions from `_Float16` yet (#351).
int f(float);
int f(double);
int use(_Float16* p) {
  return f(*p); //! error
}
