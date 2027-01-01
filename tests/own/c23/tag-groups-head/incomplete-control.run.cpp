// [basic.def]. Repeat the pointers with extern to avoid a second definition in C++.
// EXIT: 0
struct Node;
struct Node *head, *tail;
extern struct Node *tail, *head;

int main(void)
{
    if (head != 0) return 1;
    return tail != 0;
}
