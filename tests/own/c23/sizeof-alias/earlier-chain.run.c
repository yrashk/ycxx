// N3220 6.5.4.4p2,5 and 6.7.9p3.
typedef unsigned long long Counter;
typedef Counter Ticks;
typedef Ticks TimeSpan;

int main(void) {
    if (sizeof(TimeSpan) != sizeof(unsigned long long))
        return 1;
    if (sizeof(Ticks) != sizeof(Counter))
        return 2;
    if (sizeof(TimeSpan) - sizeof(TimeSpan) - 1 <= 0)
        return 3;
    return 0;
}
