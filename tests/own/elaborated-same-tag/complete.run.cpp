// [dcl.typedef] and [dcl.type.elab]. The typedef repeats the completed class name.
typedef struct Point { int x; } Point;
int read_point(struct Point *p) { return p->x; }
int main() {
    Point p{42};
    return read_point(&p) != 42;
}
