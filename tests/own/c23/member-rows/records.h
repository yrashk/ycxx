enum { GridRows = 3 };
enum { GridCols = 5 };

typedef unsigned short GridCell;

struct GridAlias {
  char leader;
  GridCell cells[GridRows][GridCols];
  int trailer;
};

struct GridLiteral {
  char leader;
  unsigned short cells[3][5];
  int trailer;
};

struct GridTranspose {
  char leader;
  unsigned short cells[5][3];
  int trailer;
};
