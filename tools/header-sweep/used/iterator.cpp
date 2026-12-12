#include <iterator>
#include <vector>
#include <list>
#include <sstream>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::vector<int> v{1, 2, 3, 4};
    std::list<int> l(v.begin(), v.end());
    auto it = l.begin();
    std::advance(it, 2);
    CHECK(*it == 3 && std::distance(l.begin(), it) == 2);
    CHECK(*std::next(v.begin()) == 2 && *std::prev(v.end()) == 4);
    std::vector<int> out;
    std::copy(v.rbegin(), v.rend(), std::back_inserter(out));
    CHECK(out.front() == 4);
    std::list<int> fr;
    std::copy(v.begin(), v.end(), std::front_inserter(fr));
    CHECK(fr.front() == 4);
    std::istringstream is("5 6 7");
    std::vector<int> nums{std::istream_iterator<int>(is), std::istream_iterator<int>()};
    CHECK(nums.size() == 3 && nums[2] == 7);
    std::ostringstream os;
    std::copy(v.begin(), v.end(), std::ostream_iterator<int>(os, ","));
    CHECK(os.str() == "1,2,3,4,");
    CHECK(std::size(v) == 4 && std::ssize(v) == 4 && !std::empty(v));
    static_assert(std::random_access_iterator<std::vector<int>::iterator>);
    static_assert(std::bidirectional_iterator<std::list<int>::iterator>);
    auto mi = std::make_move_iterator(v.begin());
    CHECK(*mi == 1);
    return 0;
}
