extern "C" {
#include "api.h"
}

int main() {
    Cell cells[] = {{41}, {-7}, {23}};
    const Cell fixed = {58};
    if (recover(&cells[2]) != &cells[2] || recover(nullptr) != nullptr)
        return 1;
    if (replace(&cells[1], 89) != &cells[1] || cells[1].value != 89)
        return 2;
    if (cells[0].value != 41 || cells[2].value != 23)
        return 3;
    if (view(&fixed) != &fixed || view(nullptr) != nullptr)
        return 4;
    return 0;
}
