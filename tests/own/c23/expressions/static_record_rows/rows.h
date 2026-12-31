#include "api.h"

int expose(void) {
    static struct Row rows[5] = {
        {13, "oak"},
        {-7, "reed"},
        {29}
    };
    return inspect(rows);
}
