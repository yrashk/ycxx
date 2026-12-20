#ifdef __cplusplus
extern "C" {
#endif

int ledger_seed = 56;
int ledger_entries[3] = { 3, 13, 23 };
extern const int ledger_scale;
const int ledger_scale = 11;

extern int ledger_external;
int ledger_read(void)
{
    return ledger_external;
}

#ifdef __cplusplus
}
#endif
