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

uint64_t read_uint64(int fd) {
    uint64_t val;
    read(fd, &val, sizeof(val));
    return be64toh(val); 
}

uint32_t read_uint32(int fd) {
    uint32_t val;
    read(fd, &val, sizeof(val));
    return be32toh(val);
}

uint16_t read_uint16(int fd) {
    uint16_t val;
    read(fd, &val, sizeof(val));
    return be16toh(val);
}   

uint8_t read_uint8(int fd) {
    uint8_t val;
    read(fd, &val, sizeof(val));
    return val;
}

void write_uint64(int fd, uint64_t value) {
    uint64_t tmp = htobe64(value); 
    write(fd, &tmp, sizeof(tmp));
}

void write_uint32(int fd, uint32_t value) {
    uint32_t tmp = htobe32(value);
    write(fd, &tmp, sizeof(tmp));
}

void write_uint16(int fd, uint16_t value) {
    uint16_t tmp = htobe16(value);
    write(fd, &tmp, sizeof(tmp));
}

void write_uint8(int fd, uint8_t value) {
    write(fd, &value, sizeof(value));
}
