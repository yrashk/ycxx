// N3096 §6.7p4. Equal size does not make signed and unsigned int compatible.
static int level;
static unsigned int level; //! error@3:21
