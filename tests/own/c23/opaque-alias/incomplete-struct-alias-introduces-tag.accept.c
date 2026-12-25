typedef struct PeerState PeerState;
typedef struct PeerState PeerState;
typedef PeerState *StateRef;

int query_state(StateRef state);
int query_state(struct PeerState *state);

struct PeerState { int incarnation; };
typedef struct PeerState PeerState;
int query_state(StateRef state);
