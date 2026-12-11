#include <memory>
#include <vector>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
struct Node {
    int value;
    std::shared_ptr<Node> next;
    std::weak_ptr<Node> prev;
    explicit Node(int v) : value(v) {}
};
struct Base { virtual ~Base() = default; virtual int id() const { return 1; } };
struct Derived : Base { int id() const override { return 2; } };
int main() {
    auto u = std::make_unique<std::string>("hello");
    CHECK(u->size() == 5);
    std::unique_ptr<std::string> u2 = std::move(u);
    CHECK(!u && *u2 == "hello");
    auto arr = std::make_unique<int[]>(4);
    arr[3] = 9;
    CHECK(arr[3] == 9);
    auto a = std::make_shared<Node>(1);
    auto b = std::make_shared<Node>(2);
    a->next = b;
    b->prev = a;
    CHECK(a.use_count() == 1 && b.use_count() == 2);
    CHECK(b->prev.lock()->value == 1);
    std::vector<std::unique_ptr<Base>> objs;
    objs.push_back(std::make_unique<Derived>());
    objs.push_back(std::make_unique<Base>());
    CHECK(objs[0]->id() + objs[1]->id() == 3);
    std::shared_ptr<Base> sb = std::make_shared<Derived>();
    CHECK(std::dynamic_pointer_cast<Derived>(sb) != nullptr);
    std::weak_ptr<Node> w = b;
    b.reset();
    a.reset();
    CHECK(w.expired());
    return 0;
}
