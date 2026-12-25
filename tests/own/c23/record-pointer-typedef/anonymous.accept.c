typedef struct { int measure; } ReadingPacket;

typedef volatile const ReadingPacket * const FrozenPacket;
typedef ReadingPacket const volatile * const FrozenPacket;
typedef ReadingPacket * EditablePacket;

int count_frozen(FrozenPacket packet);
int count_editable(EditablePacket packet);
