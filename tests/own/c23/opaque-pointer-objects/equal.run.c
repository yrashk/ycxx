// N3096 6.5.9 and 6.9.2. Compare two pointer objects before the extern receives its definition.
// EXIT: 0
struct Node;
extern struct Node *left;
struct Node *right;

int main(void)
{
    return left != right;
}

struct Node *left;
