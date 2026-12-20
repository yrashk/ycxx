// N3096 6.5.16.1. The pointer types have incompatible referents.
int target;
short *p = &target; //! error
