// N3096 6.2.1. A parameter hides the typedef only in its own prototype.
typedef int Count;
int inc(int Count), scale(Count n, Count factor), dec(int Count);

int main(void) {
    Count start = 5;
    return scale(inc(start), dec(start)) != 24;
}

int inc(int n) { return n + 1; }
int scale(Count n, Count factor) { return n * factor; }
int dec(int n) { return n - 1; }
