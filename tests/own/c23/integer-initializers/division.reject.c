// N3096 §§6.6p4, 6.7.10p5. The selected division cannot yield a constant.
static int value = 1 ? 7 / 0 : 42; //! error@2:20
