#include "String.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>



 String make_string(const char *src) {
    String s;
    s.length = (uint32_t) strlen(src);
    if (s.length > MAX_STRING_SIZE) {
        fprintf(stderr, "Erreur: chaîne trop longue (%u > %d)\n", s.length, MAX_STRING_SIZE);
        s.length = MAX_STRING_SIZE;
    }
    memcpy(s.data, src, s.length);
    return s;
}


String make_string_des(int fd) {
    String s;
    ssize_t bytes_read = read(fd, s.data, MAX_STRING_SIZE);
    if (bytes_read < 0) {
        perror("erreur lors de la lecture du fichier, la lecture n'a pas pu se faire");
        s.length = 0;
    } else {
        s.length = (uint32_t) bytes_read;
    }
    if ( s.length  <  MAX_STRING_SIZE )
          s.data[s.length] = '\0';
    return s;
}

void serialize_string(int fd, const String *s) {
    ssize_t written;

    // ecriture de        LENGTH
    written = write(fd, &(s->length), sizeof(uint32_t));
    if (written != sizeof(uint32_t)) {
        perror("erreur lors de l'écriture de la longeur");
        return;
    }
    // ecriture de la      DATA
    written = write(fd, s->data, s->length);
    if (written != (ssize_t)s->length) {
        perror("une erreur détectée lors de l'écriture de la data lors de la serialisation");
    }
}


String deserialize_string(int fd) {
    String s = {0};
    ssize_t bytes_read;

    // Lecture de la longueur
    bytes_read = read(fd, &(s.length), sizeof(uint32_t));
    if (bytes_read != sizeof(uint32_t)) {
        perror("Erreur lors de la lecture de la longueur");
        s.length = 0;
        return s;
    }
    // Lecture des données
    bytes_read = read(fd, s.data, s.length);
    if (bytes_read != (ssize_t)s.length) {
        perror("Erreur lors de la lecture des données");
        s.length = (uint32_t) bytes_read; // au cas où partiel
    }

    if (s.length < MAX_STRING_SIZE)
        s.data[s.length] = '\0';

    return s;
}

