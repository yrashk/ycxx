static int calls;

int connect_nodes(struct Chain *chain, struct Node *root) {
    ++calls;
    chain->entries[0].next = root;
    chain->entries[1].previous = root;
    return 0;
}
