// N3096 6.2.1 and 6.2.2. [basic.scope.block], [basic.link].
int sample(void) { return 11; }
int main(void)
{
    int sample = 29;
    {
        int sample(void), (*slot)();
        slot = sample;
        if (slot() != 11) return 1;
    }
    return sample != 29;
}
