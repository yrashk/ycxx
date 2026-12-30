#include "words.h"

bool peer_receive(WORD_PARAMS) { return WORDS_MATCH; }
bool peer_direct() { return main_receive(WORD_ARGS); }
bool peer_indirect(Receiver receive) { return receive(WORD_ARGS); }
bool peer_send_pointer() { return main_indirect(peer_receive); }
