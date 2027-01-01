// N3096 6.2.7 and 6.7.2.3. Each translation unit declares a tagless structure.
typedef struct { int value; int limit; } Reading;
int update(Reading *, int);

int remaining(const Reading *p)
{
    return p->limit - p->value;
}

int main(void)
{
    Reading sample = {17, 61};
    if (update(&sample, 31) != 30) return 1;
    return sample.value != 31 || sample.limit != 61;
}
