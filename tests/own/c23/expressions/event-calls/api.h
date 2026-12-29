struct Event { int time; int delta; };
typedef struct Event Entry;
struct Packet { int a; int b; int c; int d; };

int receive(Entry *source, struct Event value);
int combine(int, int, int, int, int, int, int, struct Packet, int);
