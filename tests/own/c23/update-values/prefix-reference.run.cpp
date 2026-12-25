// [expr.pre.incr] and [expr.post.incr]. The C++ prefix result designates the updated object.
int main() {
    int n = 5;
    int *p = &(++n);
    if (p != &n || *p != 6)
        return 1;
    int previous = n--;
    if (previous != 6 || *p != 5)
        return 2;
    return 0;
}
