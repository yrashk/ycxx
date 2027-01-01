struct tnode {
    int count;
    struct tnode *left, *right;
};
struct tnode s, *sp;
extern struct tnode *sp;

int main(void)
{
    if (s.count != 0 || sp != 0) return 1;
    s.count = 19;
    if (sp != 0) return 2;
    return s.count != 19;
}
