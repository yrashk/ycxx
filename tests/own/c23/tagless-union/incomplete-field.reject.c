struct DeferredPayload;

typedef union {
    unsigned int tag;
    struct DeferredPayload contents; //! error
} IncompleteMember;
