typedef int (*Poll)(void);
int sample(void) { return 29; }
Poll select_poll(int use)
{
    if (use) return sample;
    return nullptr;
}
