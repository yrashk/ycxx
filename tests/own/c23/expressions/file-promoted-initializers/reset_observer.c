union U { int word; unsigned char byte; };
struct S { union U u; };

extern struct S s;
extern struct S braced;
extern struct S explicit_word;

int main(void)
{
    if (s.u.word != 513) return 1;
    if (braced.u.word != 769) return 2;
    return explicit_word.u.word != 1025;
}
