// N3096 6.3.2.1 and 6.5.2.2. Widening the argument exposes the sign bit.
enum Span : short { Floor = -32768, Rise = 401 };
typedef enum Span Distance;
Distance start = Floor;
int measure(enum Span);
int measure(Distance n) { return n; }
int main(void)
{
    Distance from = start;
    const enum Span to = Rise;
    if (measure(from) != -32768) return 1;
    return measure(to) != 401;
}
