// N3096 6.2.3p1 and 6.7p3. The new ordinary name already denotes the enum type.
typedef enum { Open, Closed } State;
int State; //! error:5
