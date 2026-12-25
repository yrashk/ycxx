// N3096 6.7.8. An alias cannot change its pointed-to type.
typedef int Row[2];
typedef Row *Link;
typedef int (*Link)[3]; //! error:15
