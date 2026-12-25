// [dcl.init.string], [basic.stc.static]. The array preserves its updated first byte.
static int take() {
    static unsigned char text[] = {"ab"};
    int first = text[0];
    text[0] = 'z';
    return first;
}

int main() {
    if (take() != 'a') return 1;
    return take() != 'z';
}
