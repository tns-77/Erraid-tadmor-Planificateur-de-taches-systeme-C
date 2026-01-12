#include "String.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <stdint.h>
#include <unistd.h>
#include <endian.h>


   /** * Crée une String à partir d'une chaîne C.
    * Retourne un pointeur vers la String allouée, ou NULL en cas d'erreur.
    * Le champ data est alloué dynamiquement et doit être libéré avec free_string().
    */ 
   String* make_string(const char *src) {
        if (!src) return NULL;
        String *s = malloc(sizeof(String));
        if (!s) return NULL;
        s->length = (uint32_t) strlen(src);
        // stockage interne avec \0 facultatif
        s->data = malloc(s->length + 1);
        if (!s->data) {
            free(s);
            return NULL;
        }
        memcpy(s->data, src, s->length + 1); 
        return s;
    }

    /**
     * Libère la mémoire associée à une String.
     */
    void free_string(String *str){
        if (!str) return;      
            free(str->data);
            str->data = NULL;
            str->length = 0;
            free(str);
    }



    /**
     * Sérialise une string selon le format :
     *   LENGTH <uint32 BE>
     *   DATA[0..L-1] <uint8>
     *
     * Retourne 0 en cas de succès, -1 en cas d'erreur.
     */
    int serialize_string(int fd, const String *s) {
        if (!s) {
            return -1;
        }
        // Erreur  données incohérentes
        if (s->length > 0 && s->data == NULL) {
            return -1;
        }
        uint32_t be_len = htobe32(s->length);
        // écriture la longeur 
        ssize_t w = write(fd, &be_len, 4);
        if (w != 4) {
            return -1;
        }
        // écrire de DATA
        if (s->length > 0) {
            w = write(fd, s->data, s->length);
            if (w != (ssize_t)s->length) {
                return -1; 
            }
        }
        return 0;
    }


    /**
     * Désérialise une string depuis un descripteur de fichier.
     *
     * Lit LENGTH en big-endian, puis alloue et remplit la structure String.
     * Retourne un pointeur vers la String allouée, ou NULL en cas d'erreur.
     */
    String* deserialize_string(int fd) {
        uint32_t be_len;
        if (read(fd, &be_len, 4) != 4) return NULL;

        uint32_t length = be32toh(be_len);
        if (length > 50*1024*1024) return NULL;  // protection d'une longeur beaucoup trop grande, ici 50MO

        // allocation du buffer
        char *tmp = malloc(length + 1);
        if (!tmp) return NULL;

        // Lire les bytes de DATA
        if (read(fd, tmp, length) != (ssize_t)length) {
            free(tmp);
            return NULL;
        }

        // Ajouter '\0' pour pouvoir utiliser make_string()
        tmp[length] = '\0';

        String *s = make_string(tmp);

        free(tmp);   // make_string a recopié le buffer

        return s;
    }     

    /** 
     * Retourna la taille d'un string 
     */
    uint32_t getlength(String* str){
        return str->length;
    }
    
    /**
     * Retourne un pointeur vers les données brutes d'une String.
     */
    uint8_t* getdata(String s){
        return s.data;
    }





