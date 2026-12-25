typedef struct Journal {
    int rank;
    unsigned long serial;
    const char *memo;
    unsigned int flags;
    const int seal;
} Journal;

typedef Journal *JournalRef;

int update_journal(JournalRef const entry, int mode, int stop)
{
    if (entry == 0)
        return 11;
    if (mode & 1)
        entry->serial = (0x100000003UL);
    if (mode >= 2) {
        entry->memo = nullptr;
    }
    if (stop != 0)
        return 29;
    entry->rank = -7;
    if (mode == 3)
        return 31;
    if (mode != 0)
        entry->flags = 0x80000005U;
    return 47;
}
