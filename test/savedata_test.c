/* savedata_test.c: the save as one file and as a backup folder (src/savedata.c).
 * cc -g -O1 -fsanitize=address,undefined -Isrc test/savedata_test.c -lz -o /tmp/savedata_test && /tmp/savedata_test <an empty folder> */
#include "../src/savedata.c"
#include <assert.h>

static char ROOT[600];
static const char *at(const char *rel) {
  static char b[4][1400];
  static int k;
  k = (k + 1) & 3;
  snprintf(b[k], sizeof b[k], "%s/%s", ROOT, rel);
  return b[k];
}
static void put(const char *rel, const char *text) {
  mkdirs(at(rel));
  FILE *f = fopen(at(rel), "wb");
  assert(f && fputs(text, f) >= 0 && fclose(f) == 0);
}
static int has(const char *rel, const char *text) {
  long n = 0;
  unsigned char *b = read_all(at(rel), &n);
  const int ok = b && n == (long)strlen(text) && !memcmp(b, text, (size_t)n);
  free(b);
  return ok;
}
static void ask(const char *name) { /* (an import by name, without savedata_stage's second export) */
  put("s/import-pending", name);
}

int main(int argc, char **argv) {
  assert(argc == 2);
  snprintf(ROOT, sizeof ROOT, "%s", argv[1]);
  remove_tree(ROOT, 0), mkdir_one(ROOT);
  static const char *const SAVE[] = { "garage1", "option", "nameplate", "dlc_times.txt", "dlc_splits.txt", "dlc_state.cfg", "mods_state.cfg", "ghosts/cards", "records/my-times.rec" };
  enum { N = sizeof SAVE / sizeof SAVE[0] };
  char rel[300], name[96], old[96], why[64], path[1400];
  for (int i = 0; i < N; ++i) snprintf(rel, sizeof rel, "s/%s", SAVE[i]), put(rel, SAVE[i]);
  put("s/menu.bin", "game data"), put("s/log.txt", "log"), put("s/option.tmp", "half");

  /* out and in again: every file comes back, the game's data is not touched */
  assert(savedata_export(at("s"), "a", name, sizeof name, why, sizeof why) == 0);
  for (int i = 0; i < N; ++i) snprintf(rel, sizeof rel, "s/%s", SAVE[i]), put(rel, "changed");
  put("s/garage2", "new"), put("s/menu.bin", "game data 2");
  ask(name);
  assert(savedata_apply_pending(at("s")) == 1);
  for (int i = 0; i < N; ++i) snprintf(rel, sizeof rel, "s/%s", SAVE[i]), assert(has(rel, SAVE[i]));
  assert(has("s/menu.bin", "game data 2") && access(at("s/garage2"), F_OK) != 0);

  /* an export from before the DLC files were in the list: it does not take them away */
  mkdir_one(at("o")), put("o/garage1", "old");
  assert(savedata_export(at("o"), "b", old, sizeof old, why, sizeof why) == 0);
  snprintf(rel, sizeof rel, "o/exports/%s", old), snprintf(path, sizeof path, "%s", at(rel));
  snprintf(rel, sizeof rel, "s/exports/%s", old);
  assert(rename(path, at(rel)) == 0);
  ask(old);
  assert(savedata_apply_pending(at("s")) == 1);
  assert(has("s/garage1", "old") && has("s/dlc_times.txt", "dlc_times.txt") && access(at("s/nameplate"), F_OK) != 0);

  /* a name this version does not know is read past; one that leaves the folder is refused */
  for (int k = 0; k < 2; ++k) {
    static const char *const NM[2] = { "zzrage1", "../age1" };
    FILE *f = fopen(at(rel), "r+b");
    assert(f && fseek(f, 8 + 4 + 2, SEEK_SET) == 0 && fwrite(NM[k], 1, 7, f) == 7 && fclose(f) == 0);
    assert(savedata_check(at(rel), why, sizeof why) == (k ? -1 : 1));
    ask(old);
    if (!k) assert(savedata_apply_pending(at("s")) == 1 && access(at("s/zzrage1"), F_OK) != 0);
    else assert(savedata_apply_pending(at("s")) == -1 && access(at("age1"), F_OK) != 0);
  }

  /* the backup: the same files, no game data */
  for (int i = 0; i < N; ++i) snprintf(rel, sizeof rel, "s/%s", SAVE[i]), put(rel, SAVE[i]);
  int n = 0;
  assert(savedata_copy(at("s"), at("backup"), &n) == 0 && n == N);
  assert(has("backup/ghosts/cards", "ghosts/cards") && has("backup/nameplate", "nameplate") && access(at("backup/menu.bin"), F_OK) != 0);

  /* a file too big to read: no export, and its name in the reason */
  FILE *f = fopen(at("s/records/big"), "wb");
  assert(f && fseek(f, FILE_MAX, SEEK_SET) == 0 && fputc(1, f) == 1 && fclose(f) == 0);
  assert(savedata_export(at("s"), "c", name, sizeof name, why, sizeof why) == -1 && strstr(why, "RECORDS/BIG CANNOT BE READ"));
  savedata_file l[SAVEDATA_LIST];
  for (int i = savedata_list(at("s"), l); i-- > 0;) assert(l[i].name[0] != 'c');
  assert(savedata_copy(at("s"), at("backup"), &n) == -1 && n == N);
  puts("savedata_test: all passed");
  return 0;
}
