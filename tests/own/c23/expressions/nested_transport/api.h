struct Point { int x; int y; };
struct Label { int key; struct Point point; };
union Choice { struct Point point; int number; };
struct Row { int lane[6]; };
union Payload { int number; struct Row row; };
struct Envelope { union Payload data; };

struct Label copy_label(struct Label value);
union Choice copy_choice(union Choice value);
union Payload copy_payload(union Payload value);
struct Envelope copy_envelope(struct Envelope value);
int relay_small(struct Label label, union Choice choice);
int relay_large(union Payload payload, struct Envelope envelope);
int check_small(struct Label label, union Choice choice);
int check_large(union Payload payload, struct Envelope envelope);
