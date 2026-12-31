// N3220 6.2.7 and 6.7.7.4. Clang keeps the compatible integer formal.
// FLAGS: -fcompat=clang -pedantic-errors
// XFAIL: gcc #4511 GCC retains the enum formal and rejects the second distinct enum.
typedef enum { west = -4, east = 7 } Heading;
typedef enum { cold = -13, hot = 21 } Temperature;
typedef enum { quiet = 0, loud = 2 } Volume;
typedef enum { slow = 3, fast = 9 } Rate;

int route(int);
int route(Heading);
int route(Temperature);

int adjust(int);
int adjust(Temperature);
int adjust(Heading);

int steer(Heading);
int steer(int);
int steer(Temperature);

int cool(Temperature);
int cool(int);
int cool(Heading);

int play(unsigned int);
int play(Volume);
int play(Rate);

int repeat(unsigned int);
int repeat(Rate);
int repeat(Volume);

int amplify(Volume);
int amplify(unsigned int);
int amplify(Rate);

int pace(Rate);
int pace(unsigned int);
int pace(Volume);
