void use(int);
static_assert(sizeof(int) == sizeof(void*), "wrong pointer size"); //! error
static_assert(sizeof(int[2]));          // OK, narrowing allowed

template <class T>
void f(T t) {
  if constexpr (sizeof(T) == sizeof(int)) {
    use(t);
  } else {
    static_assert(false, "must be int-sized"); //! error
  }
}

void g(char c) {
  f(0);             // OK
  f(c);             // error on implementations where sizeof(int) > 1: must be int-sized
}
