// [conv.qual]. The pointer value still points to a const object.
typedef struct Node Entry;
int check(const Entry *const *link)
{
    Entry *node = *link; //! error
    return node == 0;
}
