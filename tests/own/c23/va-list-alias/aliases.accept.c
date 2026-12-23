#define BASE_SCAN_CURSOR __builtin_va_list

typedef BASE_SCAN_CURSOR ScanCursor;
typedef ScanCursor ReplayCursor;
typedef __builtin_va_list ScanCursor;
typedef ScanCursor ReplayCursor;

struct ArchiveCursor;
typedef ReplayCursor ArchiveCursor;
typedef __builtin_va_list ArchiveCursor;
