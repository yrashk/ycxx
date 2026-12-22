// N3220 6.7.1p4. The grouped parameter cannot redeclare an outer parameter.
int record(int id, int (*id)(int)); //! error:26
