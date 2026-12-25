// N3096 6.6p7-8 and 6.7.11p3. An initialized mutable object is not a named constant.
int limit = 9;
static_assert(limit == 9); //! error
