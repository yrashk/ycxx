#include <stack>
#include <string>
#include <vector>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
bool balanced(const std::string& s) {
    std::stack<char> st;
    for (char ch : s) {
        if (ch == '(' || ch == '[') st.push(ch);
        else if (ch == ')' || ch == ']') {
            if (st.empty()) return false;
            char open = st.top();
            st.pop();
            if ((ch == ')') != (open == '(')) return false;
        }
    }
    return st.empty();
}
int main() {
    CHECK(balanced("([()[]])") && !balanced("(]") && !balanced("(("));
    std::stack<int, std::vector<int>> s;
    for (int i = 0; i < 5; ++i) s.push(i);
    s.emplace(9);
    CHECK(s.size() == 6 && s.top() == 9);
    s.pop();
    CHECK(s.top() == 4);
    return 0;
}
