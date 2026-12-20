// N3096 6.9. An empty initializer already supplies a definition.
static int values[2] = {};
static int values[2] = {3}; //! error:12
