// N3220 6.7.3.3p7. The definition must agree with the earlier explicit base.
enum Band : unsigned char;
enum Band : unsigned short { low, high }; //! error:6
