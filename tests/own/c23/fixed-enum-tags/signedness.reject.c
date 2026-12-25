// N3220 6.7.3.3p7. Compatible bases must agree in signedness.
enum Level : unsigned short;
enum Level : signed short; //! error:6
