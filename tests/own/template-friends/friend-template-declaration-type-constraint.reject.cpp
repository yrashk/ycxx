// [temp.over.link]/6, [temp.constr.decl]/3 (#1765): a class template befriends the function
// template whose head has the same type-constraint; another template of the same name and
// signature, with a different one, gets no access. An unsatisfied constraint leaves the
// befriended template no candidate.
template <class T>
concept Small = sizeof(T) <= 4;
template <class T>
concept Big = sizeof(T) > 4;

template <class T>
class M {
    T x = 3;
    template <Small U>
    friend int f(const M<U>&);
    template <Small U>
    friend int g(const M<U>&);
};

template <Small U>
int f(const M<U>& m) { return m.x; }
template <Big U>
int f(const M<U>& m) { return m.x; } //! error
template <Small U>
int g(const M<U>& m) { return m.x; }

int main() {
    return f(M<int>{}) + f(M<double>{}) + g(M<double>{}); //! error
}
