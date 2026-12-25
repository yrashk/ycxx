#include "node.h"
struct View { const struct Node *first; };
union Storage { int number; struct View edges; };
struct Parent { union Storage payload; };
