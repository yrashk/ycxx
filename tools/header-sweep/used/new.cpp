#include <new>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
struct Widget { int a, b; Widget(int x) : a(x), b(x * 2) {} };
int main() {
    int* p = new int(5);
    CHECK(*p == 5);
    delete p;
    int* arr = new int[10]();
    CHECK(arr[9] == 0);
    delete[] arr;
    alignas(Widget) unsigned char storage[sizeof(Widget)];
    Widget* w = new (storage) Widget(3);
    CHECK(w->b == 6);
    w->~Widget();
    Widget* l = std::launder(reinterpret_cast<Widget*>(storage));
    (void)l;
    int* q = new (std::nothrow) int(7);
    CHECK(q && *q == 7);
    delete q;
    struct alignas(64) Big { char c[64]; };
    Big* b = new Big;
    CHECK(reinterpret_cast<unsigned long>(b) % 64 == 0);
    delete b;
    try {
        throw std::bad_alloc();
    } catch (const std::bad_alloc& e) {
        CHECK(e.what() != nullptr);
    }
    return 0;
}
