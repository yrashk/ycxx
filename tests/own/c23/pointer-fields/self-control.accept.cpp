// [class.mem], [dcl.ptr] and [dcl.array]. Node can contain pointers to itself.
struct Node {
    struct Node *parent;
    struct Node *children[2];
};
