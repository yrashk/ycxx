// N3220 6.7.3.4p13 and 6.7.7.4p5. Both parameters refer to the visible incomplete type.
struct Port;
int poll_port(struct Port *port);
int poll_port(struct Port *);
