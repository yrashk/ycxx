typedef enum { West = -23, East = 17 } Direction;
typedef Direction Bearing;
typedef enum { Low = 0, High = 41 } Band;

int move_by(Bearing, int);
unsigned int amplify(Band);
Direction echo(Direction);
int save_band(Band, int *);
