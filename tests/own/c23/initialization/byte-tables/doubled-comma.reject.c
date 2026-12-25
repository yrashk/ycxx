// N3220 §6.7.11p1. A trailing comma cannot follow another comma.
static const unsigned char table[3] = {1, 2,,}; //! error@2:45
