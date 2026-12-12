// FLAGS: -fno-rtti
// -fno-rtti removes typeid, as it does under GCC and Clang.
#include <typeinfo>
bool same() { return typeid(int) == typeid(long); } //! error
