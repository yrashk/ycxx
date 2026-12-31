static int low;
static int high;
static int code;
static int optional;
static int retained;
static int replacement;
static int observations;
static int unexpected;

int evaluate(int input)
{
    if (input == 13) ++optional;
    else if (input == 14) ++retained;
    else if (input == 15) ++replacement;
    else ++unexpected;
    return input * 5;
}

int observe(struct Reading *p)
{
    ++observations;
    return p->low != low || p->high != high || p->code != code;
}

int main(void)
{
    low = 5;
    code = 22;
    if (arithmetic(4) || observations != 1) return 1;
    low = -13;
    code = 10;
    if (arithmetic(-2) || observations != 2) return 2;
    low = 75;
    high = 70;
    code = 2;
    if (revised(13) || observations != 3) return 3;
    if (retained != 1 || replacement != 1 || unexpected) return 4;
    // The overwritten call may be omitted. No ordering is imposed on the calls.
    return optional > 1;
}
