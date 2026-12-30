typedef enum { stalled = -9, running = 12 } State;
typedef State Reading;
typedef enum { empty = 0, full = 60 } Level;
typedef Level Amount;

struct Tank { int pressure; };

State inspect(const struct Tank *);
Amount measure(int);
Reading decode(int);
