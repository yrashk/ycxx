// [dcl.init], [expr.assign] and [expr.post.incr]. Ordinary integer control.
// EXIT: 0
int main(void) {
    int slot = 65539;
    int first = slot;
    slot = -65538;
    int old = slot++;
    int last = slot;
    if (first != 65539) return 1;
    if (old != -65538) return 2;
    if (last != -65537) return 3;
    return 0;
}
