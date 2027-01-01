extern "C" unsigned long bytes();
extern "C" unsigned long single();
extern "C" unsigned long extended();
extern "C" unsigned long alignment();

int main()
{
    if (bytes() != 2 * sizeof(int) + 3 * sizeof(double)) return 1;
    if (single() != sizeof(float)) return 2;
    if (extended() != sizeof(long double)) return 3;
    return alignment() != alignof(double);
}
