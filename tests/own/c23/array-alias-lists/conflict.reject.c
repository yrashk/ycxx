// N3096 6.7. The repeated typedef has a different bound.
typedef int Row[2];
typedef int Item, Row[3]; //! error:19
