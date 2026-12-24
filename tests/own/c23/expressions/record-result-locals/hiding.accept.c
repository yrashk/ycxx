// N3220 6.2.1 and 6.7.9. Inside the body Entry now denotes the local pointer.
typedef struct { int value; } State;
typedef State Entry;
Entry *keep(State *input)
{
    State *Entry = input;
    return Entry;
}
