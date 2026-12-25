// N3220 6.7.3.4p1. Removing const changes the corresponding member type.
typedef struct Page { int count; } Sheet;
struct Book { const Sheet cover; };
struct Book { Sheet cover; }; //! error:8
