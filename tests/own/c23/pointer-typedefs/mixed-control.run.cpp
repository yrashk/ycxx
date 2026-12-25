// [dcl.typedef] and [dcl.ptr]. A const pointer can update a mutable object.
typedef int *const Anchor, Number, *Cursor;

int main() {
    Number n = 7;
    Anchor first = &n;
    {
        typedef const int *Cursor, *const View;
        View p = first;
        Cursor q = p;
        if (*q != 7) return 1;
    }
    Cursor q = first;
    *q = 42;
    return *first != 42;
}
