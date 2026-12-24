typedef unsigned int Word;
enum { Bias = 5, Tick = 2 };

int int_body_words(int input)
{
    int answer = 11;
    int source = input;
    Word raw = source, early = raw + Bias, Bias = early - Tick, selected = Bias ^ 0x80000000U;
    while (selected) {
        answer = (selected >> 31) + (selected & 7U);
        selected = 0U;
    }
    return answer;
}

int int_body_parameter(int Bias)
{
    int answer = 7;
    unsigned int bits = Bias;
    Word upper = bits >> 31;
    while (bits) {
        answer = upper;
        bits = 0U;
    }
    return answer;
}

int int_body_nonzero(int input)
{
    Word bits = input;
    if (bits)
        return 23;
    return 4;
}

int int_body_high_bit(int input)
{
    Word bits = input;
    if (bits >> 31)
        return 31;
    return 7;
}
