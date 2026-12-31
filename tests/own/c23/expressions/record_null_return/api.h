struct Key { int id; };
typedef struct Key Key;
typedef struct { int id; } Badge;
typedef Badge *BadgeRef;

struct Key *named_zero(void);
const Key *named_null(void);
BadgeRef anonymous_zero(void);
Badge *anonymous_null(void);
