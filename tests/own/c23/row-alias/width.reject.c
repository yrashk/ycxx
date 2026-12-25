// N3096 6.7. The second prototype changes the row width.
typedef int (*View)[2];
int read_row(View p);
int read_row(int (*p)[3]); //! error:5
