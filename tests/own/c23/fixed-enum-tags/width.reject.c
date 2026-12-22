// N3220 6.7.3.3p7. Only the declaration for Blue conflicts with its earlier base.
enum Red : unsigned short;
enum Blue : unsigned short;
enum Red : short unsigned;
enum Blue : unsigned int; //! error:6
