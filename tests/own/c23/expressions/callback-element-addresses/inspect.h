#include "row.h"

int previous(struct Row *rows, int j, Check check);
int via_field(struct Policy *policy, const struct Row *rows, int j);

static const struct Row *left;
static const struct Row *right;
static int visits;

int matches(const struct Row *a, const struct Row *b) {
    ++visits;
    return a == left && b == right;
}
