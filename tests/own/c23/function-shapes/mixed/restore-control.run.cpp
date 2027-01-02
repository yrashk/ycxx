// [basic.scope.block], [basic.lookup.qual]. The definitions follow the calls.
// EXIT: 0
int sample();
int *locate();

int main()
{
    int sample = 73;
    {
        int (*sample)() = &::sample;
        if (sample() != 41) return 1;
        if (*locate() != 17) return 2;
    }
    return sample != 73;
}

int value = 17;
int sample() { return 41; }
int *locate() { return &value; }
