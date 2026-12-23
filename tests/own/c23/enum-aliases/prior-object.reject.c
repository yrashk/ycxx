// N3096 6.2.3p1 and 6.7p3. The alias conflicts with an earlier ordinary identifier.
int State;
typedef enum { Open, Closed } State; //! error:31
