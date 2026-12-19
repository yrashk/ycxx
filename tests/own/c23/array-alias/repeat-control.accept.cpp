// [dcl.typedef], [dcl.array]. Equivalent fixed array types may be named again.
typedef unsigned short Unit;
typedef Unit Row[sizeof(Unit) == 2 ? 3 : 1];
typedef unsigned short Row[3U];
