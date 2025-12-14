/**
 * integers.h
 *
 * Déclarations des fonctions de lecture/écriture d'entiers non signés
 * depuis/vers un descripteur de fichier en format big-endian.
 * Permet la sérialisation/désérialisation portable des structures binaires.
 *
 * Fonctions :
 *   - read_uint64(fd) / write_uint64(fd, value) : entiers 64 bits
 *   - read_uint32(fd) / write_uint32(fd, value) : entiers 32 bits
 *  - read_uint16(fd) / write_uint16(fd, value) : entiers 16 bits
 *   - read_uint8(fd)  / write_uint8(fd, value)  : entiers 8 bits
 *
 * Auteur : TALBI Anis
 */
#ifndef INTEGERS_H
#define INTEGERS_H

#include <stdint.h>
#include <stddef.h>

int read_full(int fd, void *buf, size_t n);
int write_full(int fd, const void *buf, size_t n);

uint64_t read_uint64(int fd);
uint32_t read_uint32(int fd);
uint16_t read_uint16(int fd);
uint8_t  read_uint8(int fd);

void write_uint64(int fd, uint64_t value);
void write_uint32(int fd, uint32_t value);
void write_uint16(int fd, uint16_t value);
void write_uint8(int fd, uint8_t value);

#endif