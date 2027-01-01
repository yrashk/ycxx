static int visits;
static int optional;
static int required;
static int unexpected;

int effect(int n)
{
    if (n == 31) ++optional;
    else if (n == 37) ++required;
    else ++unexpected;
    return n + 2;
}

int inspect_byte(union Narrow *p)
{
    ++visits;
    return p->byte != (unsigned char)-3;
}

int inspect_full(union Wide *p)
{
    ++visits;
    return p->full != 1028;
}

int inspect_left(union Pair *p)
{
    ++visits;
    return p->left != -41;
}

int inspect_other(union Pair *p)
{
    ++visits;
    return p->other != 39;
}

int main(void)
{
    if (shrink(-3) || visits != 1) return 1;
    if (extend(1025) || visits != 2) return 2;
    if (switch_back(-41) || visits != 3) return 3;
    if (switch_out(37) || visits != 4) return 4;
    // C may omit the overridden call, and does not require an evaluation order.
    return required != 1 || optional > 1 || unexpected;
}
