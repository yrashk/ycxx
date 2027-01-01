struct Node { int count; } *head, node, *tail;
extern struct Node *head;
extern struct Node node;
extern struct Node *tail;

int main(void)
{
    if (head != 0 || tail != 0) return 1;
    node.count = 23;
    if (head != 0 || tail != 0) return 2;
    return node.count != 23;
}
