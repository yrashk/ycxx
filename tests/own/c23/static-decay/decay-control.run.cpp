// [conv.array]. A writable array and a string literal both decay to pointers.
int data[2] = {7, 13};
int *first = data;

int main() {
    static const char *text = "x\0" "y";
    if (text[0] != 'x' || text[1] || text[2] != 'y' || text[3]) return 1;
    *first = 23;
    return data[0] != 23 || data[1] != 13;
}
