// N3096 6.7.2.2p16 and 6.5.3.2.
enum hue { chartreuse, burgundy, claret = 20, winedark };
enum hue *cp, col;
extern enum hue *col;
//! error@4:18
