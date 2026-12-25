// N3220 6.7.7.2 and 6.7.7.4. The final record loses its qualifier.
typedef struct Node Item;
int select_node(const struct Node **slot);
int select_node(Item **slot); //! error:5
