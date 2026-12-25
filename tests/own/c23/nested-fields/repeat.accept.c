// N3220 6.7.3.4p1,4. Repeating the inner definition preserves the type of the outer member.
struct Unit { int count; };
struct Pack { struct Unit item; };
struct Unit { int count; };
struct Pack { struct Unit item; };
