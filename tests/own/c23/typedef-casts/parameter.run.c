// N3220 §§6.2.1, 6.5.2. A parameter turns (Count) into a grouped expression.
typedef unsigned int Count;

int subtract(int Count) {
    return (Count) - 3;
}

int main(void) {
    if (subtract(10) != 7) return 1;
    if ((Count) - 3 != 0u - 3u) return 2;
    return 0;
}
