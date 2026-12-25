// N3220 6.7.1p5 and 6.7.7.4p14. A grouped redeclaration must keep the parameter type.
int sample(int);
extern int (sample)(long); //! error:13
