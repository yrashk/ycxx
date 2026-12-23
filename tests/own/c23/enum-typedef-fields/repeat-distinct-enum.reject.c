// XFAIL: clang Clang accepts a distinct enum with the same representation (#3855).
typedef enum { cell_empty = 0, cell_full = 7 } Cell;
typedef enum { pack_empty = 0, pack_full = 7 } Pack;
struct Spare { Cell reserve; };
struct Spare { Pack reserve; };  //! error:8
