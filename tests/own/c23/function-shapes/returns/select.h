// N3096 6.5.2.2 and 6.7.6.3. [dcl.fct], [expr.call].
int ping(void) { return 71; }
int (*pick(void))(void) { return ping; }
int main(void) { return pick()() != 71; }
