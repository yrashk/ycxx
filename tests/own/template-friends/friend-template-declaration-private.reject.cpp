// [class.friend]/2, [class.access]: a friend function template's specializations may name the
// class's private members; another template's may not, even of the same name and a different
// signature ([temp.over.link]).
class L {
    int x = 3;
    template <class F>
    friend F use(const L&);
};

template <class F>
F use(const L& l) { return l.x; }
template <class F>
F use(const L& l, int) { return l.x; } //! error

template <class T>
class It {
    T v{};
    template <class U>
    friend bool operator==(const It<U>&, const It<U>&);
};

template <class U>
bool operator==(const It<U>& a, const It<U>& b) { return a.v == b.v; }
template <class U>
bool other(const It<U>& a) { return a.v == 0; } //! error

int main() {
    It<int> a, b;
    return (a == b) + other(a) + use<int>(L{}) + use<int>(L{}, 0);
}
