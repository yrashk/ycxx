// [class.temporary] and [expr.static.cast]. The temporary survives the observer call.
// EXIT: 0
struct Logged {
    int *destroyed;
    ~Logged() { *destroyed = 1; }
};
int observe(const Logged *p) { return *p->destroyed; }
int main() {
    int destroyed = 0;
    int during = observe(&static_cast<const Logged&>(Logged{&destroyed}));
    if (during != 0) return 1;
    return destroyed != 1;
}
