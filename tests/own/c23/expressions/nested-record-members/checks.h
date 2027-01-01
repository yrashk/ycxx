static int matches(const struct Box *box, int a, int b, int x, int y, int z)
{
    return box->p.a == a && box->p.b == b &&
           box->buf[0] == x && box->buf[1] == y && box->buf[2] == z;
}

int main(void)
{
    if (!matches(&mixed, 0, 3, 0, 4, 5)) return 1;
    if (!matches(&braced, 7, 0, 11, 13, 0)) return 2;
    if (!matches(&flat, 17, 19, 23, 29, 31)) return 3;
    if (!matches(&patched, 37, 43, 0, 0, 0)) return 4;
    if (!matches(&replaced, 53, 0, 59, 0, 0)) return 5;
    return !matches(&onward, 0, 61, 67, 71, 0);
}
