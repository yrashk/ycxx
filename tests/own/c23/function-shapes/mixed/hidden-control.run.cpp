// [basic.lookup.qual], [conv.func]. Select the hidden namespace function.
// EXIT: 0
int sample() { return 11; }

int main()
{
    int sample = 29;
    {
        int (*slot)();
        slot = ::sample;
        if (slot() != 11) return 1;
    }
    return sample != 29;
}
