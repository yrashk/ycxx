// N3096 6.2.7 and 6.7.6.3. The parameter type changes on the second definition.
struct Route { int (*send)(int); };
struct Route { int (*send)(long); }; //! error:8
