typedef enum { Dropped = -17, Dormant = 0, Sent = 29 } Delivery;
typedef Delivery Outcome;

int round_trip(int);
Outcome route(int);
int nested(int);
