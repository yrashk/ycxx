// [expr.eq] and [conv.bool]. An incomplete class suffices to test these pointers.
// EXIT: 0
struct Node;
extern Node *left;
Node *right;

int main()
{
    if (left != right) return 1;
    if (left) return 2;
    if (!right) return 0;
    return 3;
}

Node *left;
