struct Box { int value; };

template<class T> T put(int) noexcept;
template<> inline Box put(int) noexcept;
template<> inline Box put(int n) noexcept { return {n}; }

template<class T> T width(T) noexcept(sizeof(T) == sizeof(int));
template<> int width<int>(int n) noexcept { return n + 1; }
template<> char width<char>(char n) noexcept(false) { return n; }

template<class T> T maybe(T) noexcept(false);
template<> int maybe(int n) { return n + 2; }

template<class T> int pointer(T (*)());
template<class T> int pointer(T (*)() noexcept) noexcept;
template<> int pointer(int (*f)() noexcept) noexcept { return f(); }
int value() noexcept { return 42; }

static_assert(noexcept(put<Box>(41)));
static_assert(noexcept(width(41)));
static_assert(!noexcept(width('a')));
static_assert(!noexcept(maybe(40)));

int main() {
  return put<Box>(41).value != 41 || width(41) != 42 || width('a') != 'a' ||
         maybe(40) != 42 || pointer(&value) != 42;
}
