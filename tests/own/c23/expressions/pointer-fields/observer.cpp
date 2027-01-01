extern "C" {
#include "api.h"
}

static Node anchor = {};
static int value = 7;
static int calls;

extern "C" int inspect(Node *node)
{
    ++calls;
    if (node->data != &value) return 1;
    if (calls == 1) {
        if (node->next != &anchor || node->view != &value || node->count != 13) return 2;
        node->next->count = 19;
        *node->data = -23;
        return *node->view != -23;
    }
    if (node->next || node->view || node->count) return 3;
    *node->data = 31;
    return 0;
}

int main()
{
    if (build(&value, &anchor) || calls != 1 || anchor.count != 19 || value != -23) return 1;
    return partial(&value) || calls != 2 || value != 31;
}
