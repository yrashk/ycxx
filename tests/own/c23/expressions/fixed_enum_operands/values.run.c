// N3220 6.2.1, 6.7.3.3 and 6.8.7.5. Leaving a block restores the enumerator binding.
// EXIT: 0
enum Level : signed char { floor_level = -22, second };
int level(void) { return second; }
int add_level(int second) { return second + floor_level; }
int local(void) {
    int n = 0;
    {
        int second = 37;
        n = second;
    }
    return n + second;
}
int main(void) {
    if (level() != -21) return 1;
    if (add_level(8) != -14) return 2;
    if (local() != 16) return 3;
    return 0;
}
