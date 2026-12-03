// The target is chosen by overload resolution in each specialization ([class.base.init]/6,
// [over.match.ctor]): `S<int>` and `S<long>` delegate to different constructors. #1139.
template <class T>
struct S {
    int which;
    S(int, int) : which(1) {}
    S(long, int) : which(2) {}
    S(T x) : S(x, 0) {}
};

int main() {
    S<int> a(1);
    S<long> b(1L);
    return a.which == 1 && b.which == 2 ? 0 : 1;
}
