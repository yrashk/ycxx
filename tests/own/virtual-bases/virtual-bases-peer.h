// The classes of virtual-bases.run.cpp, constructed by its Clang peer.
struct Base { virtual ~Base(); int state = 7; long flags = 3; int rdstate() const { return state; } };
template <class T> struct Ios : Base { T fill = 'x'; T get_fill() const { return fill; } };
template <class T> struct Is : virtual public Ios<T> { long gcount = 11; Is(); };
template <class T> struct Os : virtual public Ios<T> { int width = 5; Os(); };
template <class T> struct IOs : public Is<T>, public Os<T> { int both = 13; IOs(); };
struct E { char c; };
struct X : E, virtual Ios<char> { int x = 21; X(); };
IOs<char>& make_ios();
Os<char>& make_os();
X& make_x();
unsigned long peer_size_ios();
unsigned long peer_size_os();
unsigned long peer_size_x();
long peer_offset(X& x);
inline long offset_of_virtual(X& x) {
  Ios<char>& b = x;
  return reinterpret_cast<char*>(&b) - reinterpret_cast<char*>(&x);
}
