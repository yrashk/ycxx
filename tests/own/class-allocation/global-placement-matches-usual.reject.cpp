// A usual deallocator selected for placement allocation is ill-formed ([expr.new]/31).
using Size = decltype(sizeof(0));
void* operator new(Size, Size);
void operator delete(void*, Size) noexcept;

struct Object { Object(); };
Object* make() {
  return new (Size{3}) Object; //! error
}
