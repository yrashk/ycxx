// Variables with vague linkage that are initialized by code ([basic.start.dynamic], #368): each
// unit that defines one initializes it under its guard, so the program's first initialization is
// its only one. Within a unit, inline variables are initialized in declaration order.
int next();
int peer();
const void* peer_address();

inline int scalar = next();
struct Counted {
  int value;
  Counted() : value(next() * 10) {}
};
inline Counted object;  // a constructor and no destructor
struct Holder {
  static inline int member = next();
};
inline int later = scalar + object.value + Holder::member;  // after all three in each unit

template <class T> int per_type = next() + int(sizeof(T)) * 0;
template <class T> struct Box {
  static int count;
};
template <class T> int Box<T>::count = next();
