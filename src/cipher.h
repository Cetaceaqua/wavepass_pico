#ifndef CIPHER_H
#define CIPHER_H

#include <stdint.h>

typedef struct {
    uint32_t key[4];
} cipher_t;

void cipher_set_keys(cipher_t *cipher, uint32_t client_key, uint32_t reader_key);
void cipher_crypt(cipher_t *cipher, uint8_t *data, unsigned length);
uint16_t cipher_crc_ccitt(const uint8_t *data, unsigned length);

#endif
