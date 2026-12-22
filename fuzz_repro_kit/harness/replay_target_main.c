/* SPDX-License-Identifier: Apache-2.0 */
/* Strict per-target corpus replayer for LLVMFuzzerTestOneInput (zero silent skips). */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

#define MAX_CORPUS_FILE_BYTES (16u * 1024u * 1024u)

static int run_file(const char *path,
                    unsigned long long *opened,
                    unsigned long long *executed,
                    unsigned long long *open_failed,
                    unsigned long long *read_failed,
                    unsigned long long *alloc_failed,
                    unsigned long long *oversized_unexpected,
                    unsigned long long *nonzero_cb) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        (*open_failed)++;
        return 1;
    }
    (*opened)++;

    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        (*read_failed)++;
        return 1;
    }
    long sz = ftell(f);
    if (sz < 0) {
        fclose(f);
        (*read_failed)++;
        return 1;
    }
    if ((unsigned long long)sz > MAX_CORPUS_FILE_BYTES) {
        fclose(f);
        (*oversized_unexpected)++;
        return 1;
    }
    if (fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        (*read_failed)++;
        return 1;
    }

    size_t n = (size_t)sz;
    uint8_t *buf = (uint8_t *)malloc(n > 0 ? n : 1u);
    if (!buf) {
        fclose(f);
        (*alloc_failed)++;
        return 1;
    }

    if (n > 0) {
        size_t got = fread(buf, 1, n, f);
        if (got != n) {
            free(buf);
            fclose(f);
            (*read_failed)++;
            return 1;
        }
    }
    fclose(f);

    int cb_rc = LLVMFuzzerTestOneInput(buf, n);
    free(buf);
    if (cb_rc != 0) {
        (*nonzero_cb)++;
        return 1;
    }
    (*executed)++;
    return 0;
}

int main(int argc, char **argv) {
    unsigned long long submitted = 0;
    unsigned long long opened = 0;
    unsigned long long executed = 0;
    unsigned long long open_failed = 0;
    unsigned long long read_failed = 0;
    unsigned long long alloc_failed = 0;
    unsigned long long oversized_unexpected = 0;
    unsigned long long nonzero_cb = 0;
    int any_err = 0;

    if (argc == 3 && strcmp(argv[1], "--filelist") == 0) {
        FILE *lf = fopen(argv[2], "rb");
        if (!lf) {
            fprintf(stderr, "ERROR: cannot open filelist: %s\n", argv[2]);
            return 2;
        }
        char line[4096];
        while (fgets(line, sizeof(line), lf) != NULL) {
            size_t len = strlen(line);
            int has_newline = (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'));
            if (!has_newline && !feof(lf)) {
                /* Line exceeded buffer size; fail closed instead of processing truncated path. */
                read_failed++;
                any_err = 1;
                int ch;
                while ((ch = fgetc(lf)) != EOF && ch != '\n') {}
                continue;
            }
            while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
                line[--len] = '\0';
            }
            if (len == 0) {
                continue;
            }
            submitted++;
            if (run_file(line, &opened, &executed, &open_failed, &read_failed,
                         &alloc_failed, &oversized_unexpected, &nonzero_cb) != 0) {
                any_err = 1;
            }
        }
        if (ferror(lf)) {
            read_failed++;
            any_err = 1;
        }
        fclose(lf);
    } else {
        for (int i = 1; i < argc; ++i) {
            submitted++;
            if (run_file(argv[i], &opened, &executed, &open_failed, &read_failed,
                         &alloc_failed, &oversized_unexpected, &nonzero_cb) != 0) {
                any_err = 1;
            }
        }
    }

    unsigned long long skipped_unexpected =
        open_failed + read_failed + alloc_failed + oversized_unexpected + nonzero_cb;

    printf("{\"submitted\":%llu,\"opened\":%llu,\"executed\":%llu,"
           "\"skipped_expected\":0,\"skipped_unexpected\":%llu,"
           "\"open_failed\":%llu,\"read_failed\":%llu,\"alloc_failed\":%llu,"
           "\"oversized_unexpected\":%llu,\"nonzero_cb\":%llu}\n",
           submitted, opened, executed, skipped_unexpected,
           open_failed, read_failed, alloc_failed, oversized_unexpected, nonzero_cb);

    if (any_err || submitted == 0 || opened != submitted || executed != submitted || skipped_unexpected != 0) {
        return 1;
    }
    return 0;
}
