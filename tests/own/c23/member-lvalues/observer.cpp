extern "C" {
#define update_ledger cxx_update_ledger
#include "stores.h"
#undef update_ledger

int update_ledger(Ledger *, int);
}

static bool revised(const Ledger &entry)
{
    return entry.rank == 61 && entry.label == nullptr && entry.flags == 0x80000007U &&
           entry.serial == 0x10000000BUL && entry.spare == nullptr && entry.seal == 53 && entry.monitor == 59U;
}

int main()
{
    char label[] = "ledger";
    char spare[] = "spare";
    Ledger row = {31, label, 37U, 41UL, spare, 53, 59U};
    Ledger alternate = {31, label, 37U, 41UL, spare, 53, 59U};
    Ledger peer = {31, label, 37U, 41UL, spare, 53, 59U};

    if (update_ledger(nullptr, 0) != 11 || cxx_update_ledger(nullptr, 0) != 11)
        return 1;
    if (update_ledger(&row, 1) != 13 || row.rank != 31 || row.label != label || row.flags != 37U ||
        row.serial != 41UL || row.spare != spare || row.seal != 53 || row.monitor != 59U)
        return 2;
    if (update_ledger(&row, 7) != 23 || !revised(row))
        return 3;
    if (update_ledger(&alternate, 0) != 29 || !revised(alternate))
        return 4;
    if (cxx_update_ledger(&peer, 7) != 23 || !revised(peer) || label[0] != 'l' || spare[0] != 's')
        return 5;
    return 0;
}
