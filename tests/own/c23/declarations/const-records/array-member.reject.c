// N3096 6.5.2.3, 6.7.3 and 6.5.16. Both the member and its elements are const.
struct Line { int points[3]; };
void replace(void) {
    const struct Line line = {};
    line.points[1] = 42; //! error
}
