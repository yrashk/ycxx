// [dcl.typedef]. A chain of aliases preserves the compiler-provided type.
typedef __builtin_va_list ScanCursor;
typedef ScanCursor ReplayCursor;
typedef long ReplayCursor; //! error:14
