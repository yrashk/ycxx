// [basic.stc.dynamic.allocation]/1, [basic.stc.dynamic.deallocation]/2, [expr.new]: the shapes a
// placement allocation or deallocation function must have, and a new-placement with no match.
using Size = decltype(sizeof(0));
struct Arena;
struct Pool;

int* operator new(Size, Arena&); //! error
void* operator new(int, Arena&); //! error
void* operator new(Size = 8, Arena* = nullptr); //! error
void operator delete(char*, Arena&) noexcept; //! error
void* operator new[](Size, Pool&) noexcept;

int* unmatched(Arena* a) { return new (a, 1) int(1); } //! error
int* scalar_from_array(Pool& a) { return new (a) int(1); } //! error
