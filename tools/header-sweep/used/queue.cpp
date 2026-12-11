#include <queue>
#include <vector>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::queue<std::string> q;
    q.push("a");
    q.push("b");
    q.emplace("c");
    CHECK(q.size() == 3 && q.front() == "a" && q.back() == "c");
    q.pop();
    CHECK(q.front() == "b");
    std::priority_queue<int> pq;
    for (int x : {5, 1, 8, 3, 9, 2}) pq.push(x);
    CHECK(pq.top() == 9);
    pq.pop();
    CHECK(pq.top() == 8 && pq.size() == 5);
    std::priority_queue<int, std::vector<int>, std::greater<int>> minq;
    for (int x : {5, 1, 8}) minq.push(x);
    std::string order;
    while (!minq.empty()) { order += std::to_string(minq.top()); minq.pop(); }
    CHECK(order == "158");
    return 0;
}
