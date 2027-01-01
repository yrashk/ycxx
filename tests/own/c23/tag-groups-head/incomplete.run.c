// N3096 6.7.6.1 and 6.9.2. Each file-scope pointer declarator supplies its own star.
// EXIT: 0
struct Node;
struct Node *head, *tail;
struct Node *tail, *head;

int main(void)
{
    if (head != 0) return 1;
    return tail != 0;
}
