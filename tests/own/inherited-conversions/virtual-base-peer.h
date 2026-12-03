// The classes of virtual-base.run.cpp, constructed by its Clang peer (native construction of a
// class with virtual bases is #1780).
struct V {
  int v = 1;
  explicit operator bool() const { return v != 0; }
  operator int() const { return v; }
};
struct I : virtual V { I(); };
struct O : virtual V { O(); };
struct IO : I, O { IO(); };
struct L : virtual V {
  L();
  operator int() const { return 40; }
};
struct D : L, O { D(); };
I& make_i();
IO& make_io();
D& make_d();
