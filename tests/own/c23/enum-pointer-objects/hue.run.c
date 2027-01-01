// N3096 6.7.2.2p16 and 6.5.3.2.
// EXIT: 0
enum hue { chartreuse, burgundy, claret = 20, winedark };
enum hue col, *cp;

int main(void) {
    if (cp != 0) return 1;
    col = claret;
    cp = &col;
    if (*cp == burgundy) return 2;
    return *cp != 20;
}
