// [temp.inst]/3, [class.conv.fct]/4, [over.match.conv]/1.1: an explicit conversion function
// declared in a class template is instantiated with the class and keeps its explicit-specifier.
template <class T> struct Box {
  T v;
  explicit operator bool() const { return v != T(0); }
  explicit operator T() const { return v + T(1); }
};

template <class T> bool truthy(const Box<T>& b) { return b ? true : false; }

int main(int argc, char**) {
  Box<int> one{argc};
  Box<long> zero{argc - 1L};
  if (!one || zero) return 1;
  if (!truthy(one) || truthy(zero)) return 2;
  if (static_cast<int>(one) != argc + 1) return 3;
  if (static_cast<long>(zero) != argc) return 4;
  if (!static_cast<bool>(one)) return 5;
  return 0;
}
