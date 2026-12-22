// N3220 6.7.3.4p4,9. Separate tags may initially specify the same underlying type.
enum Red : signed int;
enum Blue : signed int;
enum Red : int;
enum Blue : signed;
