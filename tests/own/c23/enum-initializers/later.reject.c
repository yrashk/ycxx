// N3096 6.2.1p7. A skipped operand must still refer to a visible declaration.
enum { First = 1 || Later, Later = 2 }; //! error:21
