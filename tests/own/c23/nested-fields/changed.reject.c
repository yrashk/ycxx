// N3220 6.7.3.4p1. Adding const changes the type of the corresponding member.
struct Unit { int count; };
struct Pack { struct Unit item; };
struct Pack { const struct Unit item; }; //! error
