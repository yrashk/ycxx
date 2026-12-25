// N3220 6.7.3.4p4-5 and 6.7.9p3. The member type is the completed tagged structure.
typedef struct Pair { long first; long second; } Bounds;
typedef struct {
    int count;
    Bounds range;
    char flag;
} Record;
