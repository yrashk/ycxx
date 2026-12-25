// N3096 6.2.1p7. An upcoming typedef cannot supply a type name here.
int bytes = sizeof(Unit); //! error:20
typedef unsigned short Unit;
