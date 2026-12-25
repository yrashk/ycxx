// N3096 6.2.1, 6.2.3 and 6.7.8. Enter and leave three hidden names together.
typedef int Width;

static int add(int n) {
    return n + 1;
}

int main(void) {
    int count = 8;
    {
        typedef unsigned char Width;
        typedef short count;
        typedef long long add;
        Width low = (Width)257;
        count step = -3;
        add total = step + low;
        if (sizeof(count) != 2 || sizeof(add) != 8) return 1;
        if (total != -2) return 2;
    }
    Width result = add(count);
    if (sizeof(Width) != 4) return 3;
    return result != 9;
}
