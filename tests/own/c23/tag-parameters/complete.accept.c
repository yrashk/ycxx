// N3220 6.7.3.4p13 and 6.7.7.2p1. Each parameter uses the complete structure type.
struct Point { int x; int y; };
int compare(int axis, const struct Point *left, struct Point const *right);
