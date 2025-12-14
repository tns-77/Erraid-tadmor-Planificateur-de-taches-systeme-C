/**
 * integers.c
 *
 * Fonctions utilitaires pour lire/écrire des entiers non signés
 * (uint8_t, uint16_t, uint32_t, uint64_t) depuis/vers un descripteur de fichier
 * en format big-endian. Assure la portabilité des fichiers binaires
 * entre architectures avec endianness différentes.
 *
 * Fonctions :
 *   - read_uint64(fd) / write_uint64(fd, value)
 *   - read_uint32(fd) / write_uint32(fd, value)
 *  - read_uint16(fd) / write_uint16(fd, value)
 *   - read_uint8(fd)  / write_uint8(fd, value)
 *
    * Auteur : TALBI Anis
 */
#include "integers.h"
#include <unistd.h>
#include <endian.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

static int read_full(int fd, void *buf, size_t n) {
    size_t off = 0;
    while (off < n) {
        ssize_t r = read(fd, (char*)buf + off, n - off);
        if (r == 0) return -1;
        if (r < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        off += r;
    }
    return 0;
}

static int write_full(int fd, const void *buf, size_t n) {
    size_t off = 0;
    while (off < n) {
        ssize_t w = write(fd, (const char*)buf + off, n - off);
        if (w < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        off += w;
    }
    return 0;
}

uint64_t read_uint64(int fd) {
    uint64_t val;
    if (read_full(fd, &val, sizeof(val)) < 0) return 0;
    return be64toh(val); 
}

uint32_t read_uint32(int fd) {
    uint32_t val;
    if (read_full(fd, &val, sizeof(val)) < 0) return 0;
    return be32toh(val);
}

uint16_t read_uint16(int fd) {
    uint16_t val;
    if (read_full(fd, &val, sizeof(val)) < 0) return 0;
    return be16toh(val);
}   

uint8_t read_uint8(int fd) {
    uint8_t val;
    if (read_full(fd, &val, sizeof(val)) < 0) return 0;
    return val;
}

void write_uint64(int fd, uint64_t value) {
    uint64_t tmp = htobe64(value); 
    write_full(fd, &tmp, sizeof(tmp));
}

void write_uint32(int fd, uint32_t value) {
    uint32_t tmp = htobe32(value);
    write_full(fd, &tmp, sizeof(tmp));
}

void write_uint16(int fd, uint16_t value) {
    uint16_t tmp = htobe16(value);
    write_full(fd, &tmp, sizeof(tmp));
}

void write_uint8(int fd, uint8_t value) {
    write_full(fd, &value, sizeof(value));
}
