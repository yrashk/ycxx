typedef struct LockedMailbox {
    char *const label;
} LockedMailbox;
typedef LockedMailbox *LockedRef;

int erase_locked(LockedRef box)
{
    box->label = nullptr;
    return 47;
}
//! error[ycxx]@8:10
//! error[gcc]@8:16
//! error[clang]@8:16
