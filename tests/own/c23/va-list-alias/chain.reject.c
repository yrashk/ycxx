// N3096 6.7p3 and 6.7.8p3. The builtin type remains distinct from long.
typedef __builtin_va_list ScanCursor;
typedef ScanCursor ReplayCursor;
typedef long ReplayCursor; //! error:14
