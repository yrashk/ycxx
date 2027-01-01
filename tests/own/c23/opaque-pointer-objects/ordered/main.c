// N3096 6.2.2 and 6.5.9. The other translation unit defines the external pointer.
struct Node;
extern struct Node *left;
struct Node *right;

int main(void)
{
    if (left == right) return 0;
    return 1;
}
