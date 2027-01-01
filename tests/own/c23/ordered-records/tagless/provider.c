// N3096 6.2.7 and 6.7.6.3. Compatibility does not depend on matching typedef names.
typedef struct { int value, limit; } Measurement;
int remaining(const Measurement *);

int update(Measurement *p, int n)
{
    p->value = n;
    return remaining(p);
}
