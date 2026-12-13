// PP-EXPECT: unsigned char c23_embed_payload[] = { 91, 65, 90, 93 }; unsigned char c23_embed_empty[] = { 17 }; unsigned char c23_embed_limited[] = { 23 };

unsigned char c23_embed_payload[] = {
#embed "payload.txt" prefix(91,) suffix(,93) if_empty(17)
};

unsigned char c23_embed_empty[] = {
#embed "empty.txt" prefix(91,) suffix(,93) if_empty(17)
};

unsigned char c23_embed_limited[] = {
#embed "payload.txt" limit(0) prefix(91,) suffix(,93) if_empty(23)
};
