// N3096 6.7. Equal element counts cannot compensate for swapped dimensions.
typedef int Row[2];
extern int data[2][3];
Row data[3]; //! error:5
