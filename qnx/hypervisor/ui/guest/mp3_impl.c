/* The implementation of the third-party MP3 decoder (../third_party/dr_mp3.h, public domain or MIT-0, built on minimp3, CC0), compiled
 * as C on its own so that the C++ code of the guest only includes its declarations (docs/studies/S11, S12). Not modified.
 * The decoder reads from memory only: no file functions and no standard I/O are compiled in. */
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "../third_party/dr_mp3.h"
