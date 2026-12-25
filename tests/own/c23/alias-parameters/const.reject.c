// N3220 6.7.7.2p2 and 6.7.7.4p14. Qualifying the pointer cannot restore pointee const.
typedef struct Device Port;
int inspect(const struct Device *);
int inspect(Port *const source); //! error:5
