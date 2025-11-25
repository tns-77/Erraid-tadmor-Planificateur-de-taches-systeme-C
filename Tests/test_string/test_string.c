#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

#include "../../src/Serialisation/String.h"

/* ============================================================
   Fonctions de test
   ============================================================ */

int test_make_string() {
    String *s = make_string("hello");
    if (!s) return 1;
    if (s->length != 5) return 2;
    if (memcmp(s->data, "hello", 5) != 0) return 3;

    free_string(s);
    return 0;
}

int test_serialize_and_deserialize_basic() {
    String *s = make_string("bonjour");

    // fichier temporaire
    FILE *f = tmpfile();
    if (!f) return 1;
    int fd = fileno(f);

    if (serialize_string(fd, s) != 0) {
        free_string(s);
        return 2;
    }

    // revenir au début du fichier
    lseek(fd, 0, SEEK_SET);

    String *d = deserialize_string(fd);
    if (!d) {
        free_string(s);
        return 3;
    }

    if (d->length != s->length) return 4;
    if (memcmp(d->data, s->data, s->length) != 0) return 5;

    free_string(s);
    free_string(d);
    return 0;
}

int test_empty_string() {
    String *s = make_string("");

    FILE *f = tmpfile();
    if (!f) return 1;
    int fd = fileno(f);

    if (serialize_string(fd, s) != 0) {
        free_string(s);
        return 2;
    }

    lseek(fd, 0, SEEK_SET);

    String *d = deserialize_string(fd);
    if (!d) {
        free_string(s);
        return 3;
    }

    if (d->length != 0) return 4;

    free_string(s);
    free_string(d);
    return 0;
}

int test_null_input() {
    // serialize(NULL) doit échouer
    FILE *f = tmpfile();
    if (!f) return 1;

    int fd = fileno(f);

    if (serialize_string(fd, NULL) != -1)
        return 2;

    return 0;
}

/* ============================================================
   Main : exécute tous les tests
   ============================================================ */

int main() {
    int err = 0;

    printf("Test make_string... ");
    if ((err = test_make_string()) != 0) {
        printf("FAILED (%d)\n", err);
        return err;
    }
    printf("OK\n");

    printf("Test serialize + deserialize... ");
    if ((err = test_serialize_and_deserialize_basic()) != 0) {
        printf("FAILED (%d)\n", err);
        return err;
    }
    printf("OK\n");

    printf("Test empty string... ");
    if ((err = test_empty_string()) != 0) {
        printf("FAILED (%d)\n", err);
        return err;
    }
    printf("OK\n");

    printf("Test serialize(NULL)... ");
    if ((err = test_null_input()) != 0) {
        printf("FAILED (%d)\n", err);
        return err;
    }
    printf("OK\n");

    printf("\n=== ALL TESTS PASSED ===\n");
    return 0;
}
