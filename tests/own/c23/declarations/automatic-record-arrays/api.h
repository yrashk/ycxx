typedef struct Row { int key; int count; } Row;
typedef Row Entry;
typedef struct { int code; } Marker;

int inspect(Row *source, Entry *copy, struct Row *selected, int index);
int exchange(int index);
