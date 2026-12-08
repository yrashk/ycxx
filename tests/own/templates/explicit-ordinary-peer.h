template<int Number> struct Holder {
  int read() const;
};

namespace Named {
template<class T> int read(T value);
}
