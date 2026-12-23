// REQUIRES: linux
// PARITY: #3424 tracks native C va_list integration on other targets.
typedef __builtin_va_list LedgerCursor;
typedef LedgerCursor ReportCursor;
typedef ReportCursor DispatchCursor;

extern int dispatch_ledger(unsigned channel, DispatchCursor cursor, int mark);
extern int dispatch_ledger(unsigned, LedgerCursor, int);
extern int reserve_ledger(int DispatchCursor);
extern int flush_ledger(DispatchCursor);
