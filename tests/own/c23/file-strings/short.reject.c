// N3096 6.2.7 and 6.7.10. The embedded zero requires an element.
extern unsigned char tag[2];
unsigned char tag[] = "a\0b"; //! error:23
