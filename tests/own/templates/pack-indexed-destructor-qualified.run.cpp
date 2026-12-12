// XFAIL: gcc GCC 16.2 looks the pack name up in the qualifier's class (compatibility.toml, pack-indexed-qualified-destructor)
// [expr.prim.id.qual], [expr.prim.id.dtor]: a qualified destructor name can name a pack-indexed
// type; the call runs the nominated base's destructor.
int bases = 0, derived = 0;
struct Base {
  ~Base() { ++bases; }
};
struct Derived : Base {
  ~Derived() { ++derived; }
};
union Storage {
  Derived object;
  Storage() noexcept : object{} {}
  ~Storage() {}
};

template<class... T>
void destroy(void* object) {
  static_cast<T...[0]*>(object)->Base::~T...[1]();
}

int main() {
  Storage storage;
  destroy<Derived, Base>(&storage.object);
  return bases == 1 && derived == 0 ? 0 : 1;
}
