// N3096 6.5.3.3, 6.5.9 and 6.8.4.1. Testing the pointer does not access its referent.
// EXIT: 0
struct Node;
struct Node *p;

int main(void)
{
    if (0 == p) return 0;
    return 1;
}
