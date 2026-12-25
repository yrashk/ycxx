// N3096 6.10.1p7,13 and 6.10.3.2p3-4.
// N3220 6.10.2p7,13 and 6.10.4.2p3-4.
// PP-EXPECT: int nested_probe = 1;
// PP-EXPECT: unsigned char nested_bytes[] = {81};

#if __has_embed("inputs/outer.txt" limit(\
    __has_embed("inputs/outer.txt" limit(\
        __has_embed("inputs/inner.txt") == __STDC_EMBED_FOUND__)) == __STDC_EMBED_FOUND__)) == __STDC_EMBED_FOUND__
int nested_probe = 1;
#elif __has_embed("inputs/outer.txt" limit((__has_embed("inputs/inner.txt") == __STDC_EMBED_EMPTY__))) == __STDC_EMBED_FOUND__
int nested_probe = 2;
#else
int nested_probe = 0;
#endif

unsigned char nested_bytes[] = {
#embed "inputs/outer.txt" limit(__has_embed("inputs/inner.txt")) if_empty(0)
};
