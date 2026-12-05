// [basic.stc.dynamic.allocation]/1, [basic.stc.dynamic.deallocation]/2: a global allocation
// function returns `void*` and takes `size_t` first, a deallocation function returns `void` and
// takes `void*` first, and either can take further parameters, defaulted, variadic or of class
// type. A non-replaceable one may be inline. A new-placement names them ([expr.new]).
using Size = decltype(sizeof(0));
struct Arena {
  unsigned char storage[64];
};
enum class Kind { small, large };

void* operator new(Size, Arena&, Kind = Kind::small);
void operator delete(void*, Arena&, Kind) noexcept;
inline void* operator new[](Size bytes, Arena& a, int offset) noexcept {
  return bytes + offset <= sizeof a.storage ? a.storage + offset : nullptr;
}
void operator delete[](void*, Arena&, int) noexcept {}
void* operator new(Size, const char* file, int line, ...) noexcept;
void* operator new(Size, void*, int);

int* small(Arena& a) { return new (a) int(1); }
int* large(Arena& a) { return new (a, Kind::large) int(2); }
long* offset(Arena& a, Size n) { return new (a, 8) long[n]; }
short* traced(int line) { return new (__FILE__, line, 'x', 3L) short(); }
char* reused(void* p) { return new (p, 0) char('c'); }
template <class T> T* generic(Arena& a, Size n) { return new (a, 0) T[n](); }
unsigned* instance(Arena& a) { return generic<unsigned>(a, 2); }
