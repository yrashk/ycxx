// [dcl.enum], [basic.link] and [basic.start.static].
// EXIT: 0
enum hue { chartreuse, burgundy, claret = 20, winedark };
enum hue col;
extern enum hue col;

int main(void) {
    if (col != chartreuse) return 1;
    col = winedark;
    return col != 21;
}
