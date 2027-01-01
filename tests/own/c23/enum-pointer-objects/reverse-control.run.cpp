// [dcl.enum], [basic.link] and [basic.start.static].
// EXIT: 0
enum hue { chartreuse, burgundy, claret = 20, winedark };
typedef enum hue Color;
Color *cp, col;

int main(void) {
    if (col != chartreuse) return 1;
    cp = &col;
    *cp = burgundy;
    return col != 1;
}
