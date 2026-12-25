// N3096 6.7.2.3p1 and 6.7.6.1p2. The pointer itself gains a qualifier.
struct Device;
struct Port { struct Device *owner; };
struct Port { struct Device *const owner; }; //! error
