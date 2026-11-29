// [over.match.copy]/1.2, [over.match.conv]/1.1, [dcl.init.general]/16.7: copy-initialization does
// not consider explicit conversion functions, in a class or a class template.
template <class T> struct Box {
  T v;
  explicit operator bool() const { return v != T(0); }
};

struct Flag {
  explicit operator bool() const { return true; }
};

bool a = Box<int>{1}; //! error
bool f(Flag x) { return x; } //! error
int c = Flag{}; //! error
