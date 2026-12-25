// N3220 6.2.1 and 6.2.3. The first parameter hides the typedef but leaves the tag visible.
struct Event { int code; };
typedef int Event;
extern int combine(int Event, struct Event item);
extern int combine(Event, struct Event);
