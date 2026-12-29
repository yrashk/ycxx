// N3220 6.7.7.4. Neither parameter requires completion in a prototype.
struct Event;
extern int receive(struct Event item, const struct Event *previous);
extern int receive(const struct Event, const struct Event *);
