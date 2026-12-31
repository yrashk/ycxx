// N3096 6.7 and 6.7.8. The repeat through the same tag preserves the first binding.
typedef struct North { int count; } Upper;
typedef struct South { int count; } Lower;
typedef Upper Selected;
typedef struct North Selected;
typedef Lower Selected; //! error:15
