// N3096 §§6.6p3, 6.7.10p5. The initializer evaluates the call.
int next_value(void);
const int value = next_value(); //! error@3:19
