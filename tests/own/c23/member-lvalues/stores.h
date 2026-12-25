typedef struct Ledger {
    int rank;
    const char *label;
    unsigned int flags;
    unsigned long serial;
    char *spare;
    const int seal;
    volatile unsigned int monitor;
} Ledger;

typedef Ledger *LedgerRef;

int update_ledger(LedgerRef const row, int mode)
{
    if (row == 0)
        return 11;
    if (mode == 1)
        return 13;
    row->rank = ((-17));
    row->label = nullptr;
    row->flags = (0x80000007UL);
    row->serial = ((0x10000000BUL));
    row->spare = 0;
    row->rank = (+61U);
    if (mode == 7)
        return 23;
    return 29;
}
