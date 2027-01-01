static int calls;
static int batches;
static int frames;
static int input;

int triple(int value)
{
    ++calls;
    return value * 3;
}

int inspect_batch(struct Batch *p)
{
    ++batches;
    if (p->first != 11 || p->last != 17) return 1;
    if (p->values[0] != 6 || p->values[1] != 0) return 2;
    return p->values[2] != 27 || p->values[3] != -7;
}

int inspect_frame(struct Frame *p)
{
    ++frames;
    if (p->kind != 23 || p->bytes[1] != 0 || p->bytes[2] != 0) return 1;
    return p->bytes[0] != (unsigned char)input || p->bytes[3] != (unsigned char)(input + 1);
}

int main(void)
{
    if (batch(7) || batches != 1 || calls != 1) return 1;
    input = -1;
    if (frame(input) || frames != 1) return 2;
    input = 263;
    if (frame(input) || frames != 2) return 3;
    return calls != 1;
}
