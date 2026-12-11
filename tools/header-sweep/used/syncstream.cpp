#include <syncstream>
#include <sstream>
#include <thread>
#include <vector>
#include <iostream>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::ostringstream sink;
    {
        std::osyncstream out(sink);
        out << "hello " << 42;
        CHECK(sink.str().empty());
    }
    CHECK(sink.str() == "hello 42");
    std::ostringstream shared;
    std::vector<std::thread> ts;
    for (int i = 0; i < 4; ++i)
        ts.emplace_back([&shared] { std::osyncstream(shared) << "line\n"; });
    for (auto& t : ts) t.join();
    CHECK(shared.str() == "line\nline\nline\nline\n");
    std::osyncstream(std::cout) << "synced to cout\n";
    return 0;
}
