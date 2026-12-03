// A friend defined in a nested class is not found by ordinary lookup ([class.friend]/7,
// [namespace.memdef]/3, #1277).
struct E {
  struct It {
    int v;
    friend int get(It i) { return i.v; }
  };
};
int (*p)(E::It) = get; //! error
