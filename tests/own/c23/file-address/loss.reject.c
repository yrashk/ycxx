// N3096 6.5.16.1. The conversion cannot discard the object's qualification.
static const int target = 5;
int *p = &target; //! error
