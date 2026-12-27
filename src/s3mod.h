/* The player's own mods: the mods/ folder beside the game's data, and .f3mod files, one livery, name plate or music pack to hand on.
 *
 * A .f3mod is a ZIP with everything at its top: manifest.json ("type", "name", "maker", "description" and what the type needs) and the files it
 * names. One is unpacked whole or not at all (every size and checksum), its names are plain file names, and it never writes over what is there.
 * What each type keeps where: mods/nameplate (hud.c), mods/music/<folder> (the menus' music sources), mods/liveries/<car>/<slot> (livery.c).
 * No GL and no game state in here (test/s3mod_test.c). */
#ifndef S3MOD_H
#define S3MOD_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define S3_EXT ".f3mod"
#define S3_EXT_THEIRS ".s3mod" /* Super3DX+'s own: the same inside, taken in too */
#define S3_FILE_MAX (256u << 20) /* one file in a .f3mod */
enum { S3_LIVERY, S3_PLATE, S3_MUSIC, S3_TYPES };
extern const char *const S3_TYPE_NAME[S3_TYPES];

/* A name of the player's is UTF-8, in any alphabet; how long it may be is counted in letters. S3_TEXT: the room for so many (S3_LETTERS: back), three bytes each */
#define S3_TEXT(letters) (3 * (letters) + 1)
#define S3_LETTERS(size) (((int)(size) - 1) / 3)
typedef struct {
  int type; /* S3_*, -1 not one of them */
  char name[S3_TEXT(32)], maker[S3_TEXT(24)], note[S3_TEXT(120)];
  char car[32]; /* a livery's: the car's pack (src/cardb.h CARDB_PACKS) */
} s3_info;

/* the mods folder: the program's folder's if it has one, else the one beside the data. MT3DX_NO_MODS: none ("") */
void s3_init(const char *data_dir, const char *game_dir);
const char *s3_dir(void);
/* its exports folder, made if need be */
const char *s3_exports(void);

/* files. s3_read: the whole file and a 0 after it (free it), NULL if it is not there or over max; s3_write: written beside and put in place */
uint8_t *s3_read(const char *path, size_t *size, size_t max);
int s3_write(const char *path, const void *bytes, size_t n);
int s3_is_dir(const char *path);
int s3_exists(const char *path);
void s3_mkdirs(const char *dir);
void s3_remove(const char *path); /* a file, or a folder and what is in it; a link goes, not what it points to */
const char *s3_base(const char *path);
int s3_ends(const char *name, const char *ext); /* (any case) */
int s3_is_mod(const char *name); /* it ends as a mod file, Super3DX+'s too */
/* a name as a file's: letters, digits, _ and - (at least one letter or digit, else `other`) */
void s3_slug(const char *name, const char *other, char *out, size_t n);

/* the letter at s, where the next one starts; *code: what it is, 0 when its bytes are no letter */
const char *s3_letter(const char *s, unsigned *code);
int s3_letters(const char *s); /* how many */
/* made fit to show, in place: broken bytes and the signs that turn a line's direction go, a tab or a line's end is a space; no more letters than the size
 * is for, none cut in half. s */
char *s3_clean(char *s, size_t size);
/* a file's own name without its ending, as somebody reads it (Windows: its long name) */
void s3_title(const char *path, char *out, size_t size);

/* manifest.json: strings, numbers and lists of strings by their key, wherever they are (0: not there) */
int s3_json_str(const char *json, const char *key, char *out, size_t n);
int s3_json_num(const char *json, const char *key, float *out);
int s3_json_item(const char *json, const char *key, int i, char *out, size_t n);
/* a long list: where it starts, and its strings one after another */
const char *s3_json_list(const char *json, const char *key);
int s3_json_next(const char **at, char *out, size_t n);
/* writing one: `"key": "value"`, the value's quotes and signs made safe */
void s3_json_put(FILE *f, const char *key, const char *value, const char *after);
void s3_json_quote(FILE *f, const char *value);
void s3_info_read(const char *json, s3_info *out);
/* the lines every manifest starts with, after its "{" */
void s3_info_write(FILE *f, const s3_info *i);

/* n files (their paths, and their names inside) as one .f3mod: 0, or -1 and why */
int s3_pack(const char *to, const char *const *paths, const char *const *names, int n, char *why, size_t why_n);
/* a .f3mod into `dir`, which must not be there yet: 0, or -1 and why, nothing of it left */
int s3_unpack(const char *file, const char *dir, char *why, size_t why_n);
/* a .f3mod's manifest alone (free it), NULL and why */
char *s3_peek(const char *file, char *why, size_t why_n);

/* an RGBA picture as a PNG (bottom_up: its rows start at the bottom, as GL has them): the file's bytes (free them), NULL if there is no memory */
uint8_t *s3_png(const uint8_t *rgba, int w, int h, int bottom_up, size_t *size);

#endif
