struct Node { int value; } *p;
struct Other { int x; int y; };
struct Node { int value; };
extern struct Node *p;

int main(void)
{
    return p != 0;
}
