// N3096 6.5.16. A synonym does not remove an existing element qualifier.
typedef const int Row[2];
typedef Row View;
void change(void) {
    View a = {3, 5};
    a[1] = 4; //! error
}
