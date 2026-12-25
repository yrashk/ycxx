// N3096 and N3220 6.2.1p7. The tag is visible before the typedef name comes into scope.
typedef struct Node {
    int value;
    struct Node *next;
} Node;
