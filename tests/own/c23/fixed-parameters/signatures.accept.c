// N3220 6.7.7.4p6,p14. Bounds disappear from the adjusted parameter type.
typedef int Item;
int inspect(const Item values[4]);
int inspect(const int [4]);
int inspect(const int *values);

void fill(int *values);
void fill(Item values[2]);
void fill(int values[7]);
void fill(int values[]);
