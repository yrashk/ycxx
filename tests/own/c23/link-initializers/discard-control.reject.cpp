// [dcl.init] and [conv.qual]. The link points at a const object.
struct Node { const struct Node *next; };
int check(const struct Node *root) {
    struct Node *p = root->next; //! error
    return p == 0;
}
