// #1191: a value-dependent member array bound is checked when a specialization is instantiated
// ([dcl.array]/1, [temp.inst]/3): a zero or negative bound is an error there. Naming a pointer to
// a specialization does not instantiate it.
template <int M> struct Reduced {
  static constexpr int n = M - 1;
  char b[n]; //! error
};
template <int M> struct Shifted {
  char b[M - 3]; //! error
};

Reduced<1>* p = nullptr;
Shifted<1>* q = nullptr;
Reduced<4> fine;
Shifted<5> also_fine;
Reduced<1> zero;
Shifted<2> negative;
