// N3096 6.4.5 and 6.6. Preserve the embedded zero and a byte offset.
int main(void) {
    static const char *const labels[4] = {[1] = "a\0b", &"x" "yz"[1]};
    if (labels[0] || labels[3]) return 1;
    if (labels[1][1] || labels[1][2] != 'b') return 2;
    return labels[2][0] != 'y' || labels[2][1] != 'z' || labels[2][2];
}
