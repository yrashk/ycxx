int main(void) {
    struct Node x = {1, {.number = 17}};
    struct Node y = {1, {.number = 5}};
    struct Node pair = {0, {.edges = {63, &x, &y}}};
    struct Node root = {0, {.edges = {23, &y, &pair}}};
    struct Node empty = {0, {.edges = {47, nullptr, &x}}};
    if (difference(&root) != -7) return 1;
    if (change_first(&pair) != 18 || difference(&root) != -8) return 2;
    if (change_first(&empty) != -1 || calls != 2) return 3;
    return pair.payload.edges.first != &x || y.payload.number != 5;
}
