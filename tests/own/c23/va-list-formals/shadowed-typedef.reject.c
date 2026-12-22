// REQUIRES: linux
// PARITY: #3424 tracks native C va_list integration on other targets.
typedef __builtin_va_list IndexCursor;
extern int save_index(int IndexCursor, IndexCursor values);  //! error:40
