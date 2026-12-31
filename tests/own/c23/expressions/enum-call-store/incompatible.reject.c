// N3096 6.2.7 and 6.7.6.3. Different enum types conflict as function results.
typedef enum { Cold = -7, Hot = 13 } Heat;
typedef enum { Left = -7, Right = 13 } Direction;
Heat choose(int);
Direction choose(int); //! error:11
