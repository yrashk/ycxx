#include <memory_resource>
#include <vector>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    alignas(16) unsigned char buffer[4096];
    std::pmr::monotonic_buffer_resource pool(buffer, sizeof buffer, std::pmr::null_memory_resource());
    std::pmr::vector<int> v(&pool);
    for (int i = 0; i < 100; ++i) v.push_back(i);
    CHECK(v.size() == 100 && v[99] == 99);
    CHECK(v.get_allocator().resource() == &pool);
    std::pmr::string s("a pmr string that is long enough to allocate", &pool);
    CHECK(s.size() > 20);
    std::pmr::unsynchronized_pool_resource upr;
    std::pmr::vector<std::pmr::string> names(&upr);
    names.emplace_back("x");
    CHECK(names[0].get_allocator().resource() == &upr);
    void* p = std::pmr::new_delete_resource()->allocate(64, 8);
    std::pmr::new_delete_resource()->deallocate(p, 64, 8);
    CHECK(std::pmr::get_default_resource() == std::pmr::new_delete_resource());
    return 0;
}
