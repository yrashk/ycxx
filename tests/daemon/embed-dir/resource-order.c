#include <measure.h>

#if !__has_include(<measure.h>) || __has_include(<resource-only.h>)
#error header search crossed the resource path boundary
#endif
#if __has_embed(<inputs/header-only.bin>) != __STDC_EMBED_NOT_FOUND__
#error resource search crossed the header path boundary
#endif
#if __has_embed("inputs/shared.bin") != __STDC_EMBED_FOUND__
#error quoted source-local resource not found
#endif
#if __has_embed(<inputs/shared.bin>) != __STDC_EMBED_FOUND__
#error angled explicit resource not found
#endif

int header_witness = INCLUDE_MARK;
unsigned char quoted_local[] = {
#embed "inputs/shared.bin"
};
unsigned char angled_explicit[] = {
#embed <inputs/shared.bin>
};
unsigned char quoted_no_local[] = {
#embed "inputs/remote.bin"
};
#if __has_embed(<inputs/mutable.bin>) == __STDC_EMBED_NOT_FOUND__
unsigned char mutable_resource[] = { 77 };
#else
unsigned char mutable_resource[] = {
#embed <inputs/mutable.bin> if_empty(88)
};
#endif
