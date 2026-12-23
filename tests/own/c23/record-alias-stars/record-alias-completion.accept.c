typedef struct sealed_record Sealed;
typedef Sealed Pending;
typedef Pending Completed;

struct pointer_holder {
    Completed *reference;
};

struct sealed_record {
    int code;
};

typedef Completed Exposed;

struct value_holder {
    Exposed item;
};
