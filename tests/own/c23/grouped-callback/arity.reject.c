// N3220 6.7.1p5 and 6.7.7.4p14. Only the nested parameter count changes.
int record(int (*)(int, int));
int record(int (*)(int)); //! error:5
