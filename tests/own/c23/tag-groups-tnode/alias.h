typedef struct tnode TNODE;
struct tnode {
    int count;
    TNODE *left, *right;
};
TNODE s, *sp;
extern struct tnode s;
extern struct tnode *sp;

int main(void)
{
    if (sp != 0) return 1;
    return s.count != 0;
}
