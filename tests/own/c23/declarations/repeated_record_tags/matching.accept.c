// N3220 6.2.7 and 6.7.3.4. A synonym of the same tag preserves compatibility.
struct Brief { int code; };
typedef struct Brief Summary;
struct Envelope { struct Brief data; };
struct Envelope { Summary data; };
