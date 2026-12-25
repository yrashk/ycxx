// N3220 6.7.7.1p6 and 6.7.7.4p14. The earlier grouped declaration fixes the return type.
int (sample)(int);
long sample(int); //! error:6
