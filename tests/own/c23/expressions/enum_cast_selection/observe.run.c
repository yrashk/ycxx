// N3220 6.5.2.1 and 6.5.5. Only the evaluated cast may increment the source.
// EXIT: 0
enum Step { back = -1, stay = 0, forward = 1 };
enum Other { low = -1, high = 1 };
int bump(int *p) { *p = *p + 1; return *p; }
int observe(int x) {
    int choice = _Generic((enum Step)bump(&x), enum Other: 13, enum Step: 19, default: 23);
    if (choice != 19) return 9;
    int value = (enum Step)x++;
    if (x != value + 1) return 2;
    return value;
}
int main(void) {
    if (observe(-1) != -1) return 1;
    if (observe(0) != 0) return 2;
    if (observe(1) != 1) return 3;
    return 0;
}
