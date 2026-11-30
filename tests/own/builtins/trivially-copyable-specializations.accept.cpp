// [class.prop]/1, [temp.inst]: a class template specialization is trivially copyable from its
// instantiated members, as an ordinary class is.
template<class T>
struct Plain {
  T value;
  unsigned char bytes[sizeof(T)];
};

template<class T>
struct UserCopy {
  T value;
  UserCopy(const UserCopy&) {}
};

template<class T>
struct DefaultedCopy {
  T value;
  DefaultedCopy(const DefaultedCopy&) = default;
  DefaultedCopy& operator=(const DefaultedCopy&) = default;
};

template<class T>
struct UserDestructor {
  T value;
  ~UserDestructor() {}
};

template<>
struct Plain<char> {
  char value;
  Plain(const Plain&) {}
};

static_assert(__is_trivially_copyable(Plain<double>));
static_assert(__is_trivially_copyable(Plain<int>[2]));
static_assert(!__is_trivially_copyable(Plain<char>));
static_assert(!__is_trivially_copyable(UserCopy<int>));
static_assert(__is_trivially_copyable(DefaultedCopy<int>));
static_assert(!__is_trivially_copyable(UserDestructor<int>));

