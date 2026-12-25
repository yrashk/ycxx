// N3096 6.3.2.3 and 6.7.10. Both null pointer constants initialize the same pointer value.
// EXIT: 0
#include "node.h"
int main(void) {
    struct Node *first = 0;
    const struct Node *second = nullptr;
    return first != second || second != 0;
}
