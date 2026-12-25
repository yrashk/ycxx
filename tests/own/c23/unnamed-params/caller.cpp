extern "C" int inspect(int, int *, int, const int *, int, int, int *, int, int, int *);

int main() {
    int output = 0;
    int input = 13;
    int unused = 19;
    int last = 0;
    if (inspect(3, &output, 7, &input, 11, 17, &unused, 23, 29, &last)) return 1;
    if (output != 40 || last != 14) return 2;
    return input != 13 || unused != 19;
}
