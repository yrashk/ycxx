// N3096 §6.5.1. A skipped operand still needs a declared identifier.
unsigned value = 1 ? 7u : missing; //! error@2:27
