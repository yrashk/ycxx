// Supplemental C23 case. The simple store precedes the only read.
enum Distance : short { Low = -3 };
int measure(enum Distance n) { return n; }
int main(void)
{
    enum Distance value;
    value = Low;
    return measure(value) != -3;
}
