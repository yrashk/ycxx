// [dcl.init.string]. All three arrays have room for the terminating null.
char text[] = {"a" "b"};
static signed char left[4] = "xy";
unsigned char right[] = "x\0y";

int main() {
    if (text[2] || left[2] || left[3] || right[1] || right[2] != 'y' || right[3]) return 1;
    left[0] = -7;
    right[1] = 200;
    text[0] = 'z';
    return left[0] != -7 || right[1] != 200 || text[0] != 'z';
}
