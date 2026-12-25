extern "C" {
#define update_journal cxx_update_journal
#include "journal.h"
#undef update_journal

int update_journal(Journal *, int, int);
}

static bool has_state(const Journal &entry, int rank, unsigned long serial, const char *memo, unsigned int flags)
{
    return entry.rank == rank && entry.serial == serial && entry.memo == memo && entry.flags == flags && entry.seal == 23;
}

int main()
{
    const char memo[] = "retained";
    Journal neither = {5, 17UL, memo, 19U, 23};
    Journal stopped = {5, 17UL, memo, 19U, 23};
    Journal braced = {5, 17UL, memo, 19U, 23};
    Journal both = {5, 17UL, memo, 19U, 23};
    Journal peer = {5, 17UL, memo, 19U, 23};

    if (update_journal(nullptr, 3, 0) != 11 || cxx_update_journal(nullptr, 3, 0) != 11)
        return 1;
    if (update_journal(&neither, 0, 0) != 47 || !has_state(neither, -7, 17UL, memo, 19U))
        return 2;
    if (update_journal(&stopped, 1, 1) != 29 || !has_state(stopped, 5, 0x100000003UL, memo, 19U))
        return 3;
    if (update_journal(&braced, 2, 0) != 47 || !has_state(braced, -7, 17UL, nullptr, 0x80000005U))
        return 4;
    if (update_journal(&both, 3, 0) != 31 || !has_state(both, -7, 0x100000003UL, nullptr, 19U))
        return 5;
    if (cxx_update_journal(&peer, 1, 0) != 47 || !has_state(peer, -7, 0x100000003UL, memo, 0x80000005U) || memo[0] != 'r')
        return 6;
    return 0;
}
