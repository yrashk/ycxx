// [dcl.enum], [basic.link] and [basic.start.static].
enum hue { chartreuse, burgundy, claret = 20, winedark };
enum hue *cp, col;
extern enum hue *col; //! error
