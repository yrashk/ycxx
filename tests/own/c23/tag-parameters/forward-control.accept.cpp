// [dcl.fct] and [dcl.type.elab]. The parameter name does not affect the function type.
struct Port;
int poll_port(struct Port *port);
int poll_port(struct Port *);
