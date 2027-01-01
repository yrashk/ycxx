// N3096 6.5.2.2 and 6.7.10. Direct and nested calls preserve the signed value.
enum Shift : short { Minimum = -32768 };
typedef enum Shift Step;
Step echo(enum Shift n) { return n; }
int widen(Step n) { return n; }
int measure(Step n) { return n; }
int main(void)
{
    const Step local = Minimum;
    const int direct = echo(local);
    int measured = measure(local);
    int result = widen(echo(local));
    if (direct != -32768) return 1;
    if (measured != -32768) return 2;
    return result != -32768;
}
