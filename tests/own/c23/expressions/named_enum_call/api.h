enum Outcome { Retry = -17, Pending = 0, Accepted = 31 };
struct Report { int tag; enum Outcome status; int guard; };

enum Outcome classify(int);
enum Outcome forward(int);
int initialize(int);
void save(struct Report *, int);
