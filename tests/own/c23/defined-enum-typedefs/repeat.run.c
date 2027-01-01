// N3096 6.7.2.2, 6.7.2.3 and 6.7.8.
// EXIT: 0
typedef enum Level { Low = -1, High = 2 } Old;
typedef enum Level { High = 2, Low = -1 } New;
Old relay(New value);
New relay(Old value) { return value; }

int main(void)
{
    return relay(High) != 2;
}
