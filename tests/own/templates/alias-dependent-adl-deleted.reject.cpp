template<class T> T&& declval();
void pick() = delete;

template<class T>
using Alias = decltype(pick(declval<T>()));  //! error

namespace lookup {
struct Value {};
int pick(Value) = delete;
}

using Result = Alias<lookup::Value>;
