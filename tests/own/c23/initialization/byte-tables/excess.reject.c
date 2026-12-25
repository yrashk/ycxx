// N3220 §6.7.11p3. The signed initializer has no corresponding element.
static const unsigned char table[1] = {1, -2}; //! error@2:43
