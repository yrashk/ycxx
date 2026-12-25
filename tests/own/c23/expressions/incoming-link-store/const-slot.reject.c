// N3220 6.5.17.1. The pointer object itself is const.
struct Node;
int bad(struct Node *const *link, struct Node *item) {
    *link = item; //! error:11
    return 0;
}
