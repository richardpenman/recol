/* custom_files GAME_DIR NAME OUT: writes the custom version of the game file NAME (built from
 * the custom folder, $RECOL_CUSTOM or GAME_DIR/custom) to OUT, as the game would read it. */
#include <stdio.h>

#include "platform/platform.h"

int main(int argc, char **argv)
{
    if (argc != 4) {
        fprintf(stderr, "usage: custom_files GAME_DIR NAME OUT\n");
        return 2;
    }
    plat_init_files_only(argv[1]);
    FILE *in = custom_open(argv[2]);
    if (!in) {
        fprintf(stderr, "custom_files: no custom %s\n", argv[2]);
        return 1;
    }
    FILE *out = fopen(argv[3], "wb");
    if (!out)
        return 1;
    int c;
    while ((c = fgetc(in)) != EOF)
        fputc(c, out);
    fclose(out);
    fclose(in);
    return 0;
}
