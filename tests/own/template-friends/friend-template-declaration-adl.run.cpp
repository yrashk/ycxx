// [namespace.memdef]/3, [basic.lookup.argdep]/4: a function template first declared as a friend
// is not found by ordinary lookup, but argument-dependent lookup finds it through the class, even
// before the namespace declares it.
namespace n {
struct S {
    template <class T>
    friend int f(S, T);
    int g() { return f(*this, 1); }

private:
    int v = 5;
};

template <class T>
int f(S s, T t) { return s.v + t; }

template <class T>
class C {
    template <class U>
    friend int k(const C<U>&, int);
    T v = 5;

public:
    int g() const { return k(*this, 1); }
};

template <class U>
int k(const C<U>& c, int t) { return c.v + t; }
}

int main() {
    n::S s;
    n::C<int> c;
    n::C<long> l;
    return s.g() == 6 && f(s, 0) == 5 && c.g() == 6 && k(c, 0) == 5 && k(l, 1) == 6 ? 0 : 1;
}
