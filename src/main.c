/* tinyc driver: source file in, executable out.
 *
 *   tinyc prog.mc              -> ./prog      (assemble and link with cc)
 *   tinyc -S prog.mc           -> assembly on stdout
 *   tinyc -o out prog.mc       -> ./out
 */
#include "tinyc.h"

static char *read_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "tinyc: cannot open %s\n", path);
        exit(1);
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 0) { fprintf(stderr, "tinyc: cannot read %s\n", path); exit(1); }
    char *buf = malloc((size_t)size + 1);
    if (!buf) { fprintf(stderr, "out of memory\n"); exit(1); }
    if (size && fread(buf, 1, (size_t)size, f) != (size_t)size) {
        fprintf(stderr, "tinyc: short read on %s\n", path);
        exit(1);
    }
    buf[size] = 0;
    fclose(f);
    return buf;
}

/* "dir/prog.mc" -> "prog" */
static char *base_name(const char *path) {
    const char *slash = strrchr(path, '/');
    const char *base = slash ? slash + 1 : path;
    char *out = strdup(base);
    char *dot = strrchr(out, '.');
    if (dot && dot != out) *dot = 0;
    return out;
}

int main(int argc, char **argv) {
    int dump_asm = 0;
    const char *out_path = NULL;
    const char *in_path = NULL;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-S")) dump_asm = 1;
        else if (!strcmp(argv[i], "-o")) {
            if (i + 1 >= argc) { fprintf(stderr, "tinyc: -o needs a file name\n"); return 1; }
            out_path = argv[++i];
        } else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            printf("usage: tinyc [-S] [-o out] file.mc\n");
            return 0;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "tinyc: unknown option %s\n", argv[i]);
            return 1;
        } else {
            if (in_path) { fprintf(stderr, "tinyc: only one input file\n"); return 1; }
            in_path = argv[i];
        }
    }
    if (!in_path) {
        fprintf(stderr, "usage: tinyc [-S] [-o out] file.mc\n");
        return 1;
    }

    set_source_name(in_path);
    char *src = read_file(in_path);
    TokenList toks = lex(src);
    Program *prog = parse(toks);

    char *base = base_name(in_path);

    if (dump_asm) {
        codegen(prog, stdout);
        return 0;
    }

    const char *exe = out_path ? out_path : base;

    /* The assembly lands next to the executable it produces, so a build never
     * scatters .s files into whatever directory it was started from. */
    char asm_path[1024];
    snprintf(asm_path, sizeof asm_path, "%s.s", exe);
    FILE *f = fopen(asm_path, "w");
    if (!f) {
        fprintf(stderr, "tinyc: cannot write %s\n", asm_path);
        return 1;
    }
    codegen(prog, f);
    fclose(f);

    char cmd[4096];
    snprintf(cmd, sizeof cmd, "cc -o '%s' '%s'", exe, asm_path);
    int rc = system(cmd);
    if (rc != 0) {
        fprintf(stderr, "tinyc: cc failed on %s\n", asm_path);
        return 1;
    }
    return 0;
}
