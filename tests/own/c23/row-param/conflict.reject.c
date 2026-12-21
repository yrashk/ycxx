// N3096 6.7. Only the outer array bound is removed by adjustment.
int fetch(int a[][2]);
int fetch(int (*)[3]); //! error:5
