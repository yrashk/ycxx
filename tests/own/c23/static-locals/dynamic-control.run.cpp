// [stmt.dcl] A C++ block static can be initialized at first passage.
int count;

int read_once(int input) {
    static int value = (++count, input);
    return value;
}

int main() {
    if (count != 0) return 1;
    if (read_once(13) != 13) return 2;
    if (read_once(27) != 13 || count != 1) return 3;
    return 0;
}
