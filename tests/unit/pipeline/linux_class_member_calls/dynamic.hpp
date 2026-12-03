// Dynamic classes by value (#1934): a virtual function makes the copy and move constructors
// nontrivial ([class.copy.ctor]/11), so they and the classes holding them pass by address.
// Their tables name the C++ runtime's type information, which the host links.
struct View { const char* p; unsigned long n; };
struct Dynamic {                                   // a virtual function: copies are nontrivial
  View v;
  Dynamic(View x) noexcept : v(x) {}
  virtual long get() const noexcept { return long(v.n); }
};
struct HoldsDynamic { Dynamic d; long k; };
Dynamic make_dynamic(unsigned long n) noexcept;
long take_dynamic(Dynamic d) noexcept;
long take_holds_dynamic(HoldsDynamic h) noexcept;
