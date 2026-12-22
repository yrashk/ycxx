// [class.pre] and [dcl.typedef]. A class and its typedef can have the same name.
typedef struct Node {
    int value;
    struct Node *next;
} Node;
