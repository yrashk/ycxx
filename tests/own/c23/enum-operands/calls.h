enum { DefaultMode = -7, AlternateMode = 12, NextMode };

int observe_mode(int, unsigned long, const unsigned char *, int);
int observe_plain_mode(int, int, int);

int call_visible_mode(const unsigned char *cookie, unsigned long amount)
{
    return observe_mode(DefaultMode, amount + 2UL, cookie, NextMode);
}

int call_local_mode(int prior)
{
    int DefaultMode = 31;
    return observe_plain_mode(DefaultMode, NextMode, prior);
}

int call_parameter_mode(int DefaultMode, const unsigned char *cookie, unsigned long amount)
{
    return observe_mode(DefaultMode, amount, cookie, NextMode);
}
