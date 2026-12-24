#include "selection-types.h"

static const LedgerCell first_object = {41};
static const LedgerCell second_object = {79};

int observe_selection(const LedgerCell *received_first, const LedgerCell *received_second)
{
    if (received_first == &second_object && received_second == nullptr)
        return 37;
    if (received_first == nullptr && received_second == &first_object)
        return 68;
    if (received_first == &second_object && received_second == &first_object)
        return 91;
    return 12;
}

int main(void)
{
    if (select_missing(&first_object, &second_object) != 0)
        return 1;
    if (select_missing(nullptr, &second_object) != 1)
        return 2;
    if (select_missing(&first_object, 0) != 1)
        return 3;
    if (reverse_selection(nullptr, &second_object) != 37)
        return 4;
    if (reverse_selection(&first_object, 0) != 68)
        return 5;
    return reverse_selection(&first_object, &second_object) != 91;
}
