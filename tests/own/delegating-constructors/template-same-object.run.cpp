// The target constructs the delegator's own object, and the object is destroyed once
// ([class.base.init]/6, [class.dtor]). #1139.
int dtors;

template <class T>
struct S {
    int v;
    S* self;
    S(T x, int) : v(x.get()), self(this) {}
    S(T x) : S(x, 0) {
        if (self != this) v = -100;
        v += 1;
    }
    ~S() { ++dtors; }
};

struct G {
    int get() const { return 5; }
};

int main() {
    {
        S<G> s(G{});
        if (s.v != 6) return 1;
    }
    return dtors == 1 ? 0 : 2;
}
