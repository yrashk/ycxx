// [temp.over.link]/6: a friend function template's declaration names the namespace's template
// with equivalent template-head and trailing requires-clauses, also in a class template.
template <class T>
concept Small = sizeof(T) <= 4;

class L {
    int x = 3;
    template <class U>
        requires(sizeof(U) > 1)
    friend int f(const L&, U);
    template <Small U>
    friend int g(const L&, U);
    template <class U>
    friend int h(const L&, U)
        requires Small<U>;
};

template <class U>
    requires(sizeof(U) > 1)
int f(const L& l, U u) { return l.x + int(u); }
template <Small U>
int g(const L& l, U u) { return l.x + int(u); }
template <class U>
int h(const L& l, U u)
    requires Small<U>
{
    return l.x + int(u);
}

template <class T>
class M {
    T x = 3;
    template <class U>
        requires(sizeof(U) > 1)
    friend int f(const M<U>&);
    template <class U>
    friend int h(const M<U>&)
        requires(sizeof(U) > 1);
};

template <class U>
    requires(sizeof(U) > 1)
int f(const M<U>& m) { return m.x; }
template <class U>
int h(const M<U>& m)
    requires(sizeof(U) > 1)
{
    return m.x;
}

int main() { return f(L{}, 1) + g(L{}, 1) + h(L{}, 1) + f(M<int>{}) + h(M<int>{}) - 18; }
