// N3220 6.7.7.4p14. The pointed-to type keeps its qualifier.
typedef const int *View;
int inspect(View p);
int inspect(int *p); //! error
