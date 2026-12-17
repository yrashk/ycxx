// N3096 6.6p4,17 and 6.7.11p3. The left operand requires evaluating the right operand.
static_assert(0 || 3 / 0); //! error
