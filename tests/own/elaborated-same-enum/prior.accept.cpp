// [dcl.typedef]. The tag is already visible when the typedef is introduced.
enum Phase { Idle, Busy };
typedef enum Phase Phase;
Phase echo(enum Phase value);
enum Phase echo(Phase value) { return value; }
