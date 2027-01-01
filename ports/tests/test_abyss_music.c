/* Once warm, the boss music must survive loss of access to the backing files. */
#define _GNU_SOURCE
#include "../port/sdl/disc_hold.c"
#include "../port/dc/dc_gd.c"
#include <assert.h>

void host_log(const char* fmt, ...) {}
void state_undo_touch(void* p, size_t n) {}
int dc_image_mounted(void) { return 0; }
int dc_image_file(const char* name, uint32_t* lba, uint32_t* bytes) { return 0; }
size_t dc_image_read(uint32_t lba, uint32_t bytes, uint32_t off, void* to, size_t want) { abort(); }
const char* vfs_path(int game, const char* name, char* path, size_t size) { abort(); }
void vfs_each(int game, void (*each)(void*, const char*, uint64_t), void* user) { abort(); }

int main(void) {
    char folder[] = "/tmp/abyssXXXXXX";
    const char* names[] = { "ADX_S080.BIN", "ADX_S090.BIN", "ADX_S0A0.BIN", "ADX_MENU.BIN" };
    assert(mkdtemp(folder));
    strcpy(root, folder);
    for (int i = 0; i < 4; i++) {
        FILE* f = fopen(dc_gd_path(names[i]), "wb");
        assert(f && fseek(f, 65536, SEEK_SET) == 0);
        assert(fputc(42 + i, f) != EOF && fclose(f) == 0);
    }
    unsetenv("MVC2_DC_HOLD");
    disc_hold_start(folder);
    for (int n = 0; n < 2000 && !filled; n++) usleep(1000);
    disc_hold_pause();
    assert(filled);
    for (int i = 0; i < 4; i++) assert(unlink(dc_gd_path(names[i])) == 0);
    for (int i = 0; i < 3; i++) {
        Sint32 size;
        DC_FILE* f = open_file(names[i], &size);
        unsigned char tail[4];
        assert(f && size == 65537);
        assert(dc_file_read(f, 65535, tail, sizeof tail) == 2 && tail[0] == 0 && tail[1] == 42 + i);
        assert(dc_file_read(f, size, tail, sizeof tail) == 0);
        dc_file_close(f);
    }
    Sint32 size;
    assert(!open_file(names[3], &size));
    disc_hold_drop();
    assert(!open_file(names[1], &size));
    assert(rmdir(folder) == 0);
}
