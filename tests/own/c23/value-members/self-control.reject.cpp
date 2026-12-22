// [class.mem]. The member cannot have the incomplete class type.
typedef struct Node Link;
struct Node {
    Link child; //! error:10
};
