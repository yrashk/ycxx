// N3096 6.2.1 and 6.2.2, [basic.scope.block], [basic.link].
int main(void)
{
    int sample = 73;
    {
#ifdef __cplusplus
        int sample(void), *locate(void), (*slot)();
#else
        int sample(void), *locate(), (*slot)();
#endif
        slot = &sample;
        if (slot() != 41) return 1;
        if (*locate() != 17) return 2;
    }
    return sample != 73;
}

int value = 17;
int sample(void) { return 41; }
int *locate(void) { return &value; }
