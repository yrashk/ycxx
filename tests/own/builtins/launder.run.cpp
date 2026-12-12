// #2951: Native pointer laundering preserves the type, address and evaluation count.
#if !__has_builtin(__builtin_launder)
#error __builtin_launder must be advertised
#endif

template<class T>
constexpr T* launder(T* pointer) { return __builtin_launder(pointer); }

constexpr int value = 42;
constexpr const int* pointer = launder(&value);
static_assert(pointer == &value && *pointer == 42);

int values[2];
volatile int volatile_value;
static_assert(__is_same(decltype(__builtin_launder(values)), int*));
static_assert(__is_same(decltype(__builtin_launder(&values)), int (*)[2]));
static_assert(__is_same(decltype(__builtin_launder(&volatile_value)), volatile int*));

int calls;
int* address() { ++calls; return values; }

int main() {
    int* result = launder(address());
    return result != values || calls != 1;
}
