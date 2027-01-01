// [class.bit]. A zero-width bit-field must be unnamed.
struct Bad { bool flag : 0; }; //! error
