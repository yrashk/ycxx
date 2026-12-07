// [temp.friend]: the qualified constrained friend is a member of the enclosing specialization.
template<class T> concept Member = __is_same(T, int);

template<class T> struct Task {
  template<Member R> struct State;
  struct Promise;
};

template<class T> struct Task<T>::Promise {
  template<Member> friend class Task::State;

private:
  static constexpr int value = __is_same(T, int) ? 42 : 43;
};

template<class T> template<Member R> struct Task<T>::State {
  static constexpr int get() { return Promise::value; }
};

static_assert(Task<int>::State<int>::get() == 42);
static_assert(Task<long>::State<int>::get() == 43);
