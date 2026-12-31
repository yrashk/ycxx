// [expr.sub], [expr.post.incr] and [expr.ass]. C++ requires a bound on the member.
// EXIT: 0
struct Tape { int id; int data[4]; };

int read_word(const Tape *p, int i)
{
    return p->data[i];
}

int write_word(Tape *p, int i, int value)
{
    p->data[i++] = value;
    return i;
}

int main()
{
    Tape words{271, {19, 31, 43, 71}};
    if (write_word(&words, 2, -30001) != 3 || read_word(&words, 2) != -30001)
        return 1;
    return words.id != 271 || words.data[0] != 19 || words.data[1] != 31 || words.data[3] != 71;
}
