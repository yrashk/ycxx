// N3096 6.2.1p7 and 6.5.15. A skipped operand must still resolve its type name.
typedef int Row[1 ? 4 : sizeof(Later)]; //! error
typedef int Later;
