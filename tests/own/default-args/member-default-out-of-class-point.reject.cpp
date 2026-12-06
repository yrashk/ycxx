// [dcl.fct.default]/4,6: a call sees defaults added by definitions visible to it.
struct Counter {
  int scaled(int value, int factor);
};

int before(Counter& c) { return c.scaled(5); }  //! error
int Counter::scaled(int value, int factor = 2) { return value * factor; }
int after(Counter& c) { return c.scaled(5); }
