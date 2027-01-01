// N3096 6.7.2.2 and 6.9.1. The definition passes the same enum in both directions.
enum Delta { Back = -7, Next = 11 };
enum Delta echo(enum Delta value) { return value; }
