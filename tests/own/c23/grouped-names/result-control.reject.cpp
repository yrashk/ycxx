// [dcl.meaning] and [over.load]. The result alone cannot distinguish overloads.
int (sample)(int);
long sample(int); //! error:6
