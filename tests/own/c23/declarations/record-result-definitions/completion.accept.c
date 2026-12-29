// N3096 6.2.7, 6.7.6.3 and 6.9.1. The tag is complete at the definition.
typedef struct Block Block;
Block preserve(Block);
struct Block { int lane[3]; };
struct Block preserve(const Block value) {
    return value;
}
