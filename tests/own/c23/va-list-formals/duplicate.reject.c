// REQUIRES: linux
// PARITY: #3424
// N3096 6.2.1p4 and 6.7p3. Both names have the same prototype scope.
typedef __builtin_va_list Cursor;
int inspect(Cursor values, int values);  //! error:32
