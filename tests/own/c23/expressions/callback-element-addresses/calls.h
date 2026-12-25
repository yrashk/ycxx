#include "row.h"

int previous(struct Row *rows, int j, Check check) {
    return j > 0 && check(&rows[j], &rows[j - 1]);
}

int via_field(struct Policy *policy, const struct Row *rows, int j) {
    return policy->check(&rows[j], &rows[j + 1]);
}
