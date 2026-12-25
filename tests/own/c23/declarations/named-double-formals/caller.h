int main(void)
{
    struct Node a = {17};
    struct Node *head = &a;
    const struct Node *view = &a;
    if (insert(&head, &a, -19) != -19) return 1;
    if (insert(nullptr, nullptr, 23) != 23) return 2;
    if (probe(11, &view, 53) != 42) return 3;
    if (probe(31, nullptr, 7) != -24) return 4;
    return 0;
}
