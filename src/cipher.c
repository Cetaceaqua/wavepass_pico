#include "cipher.h"

void cipher_set_keys(cipher_t *cipher, uint32_t client_key, uint32_t reader_key)
{
    cipher->key[0] = reader_key ^ 88675123u;
    cipher->key[1] = client_key ^ 521288629u;
    cipher->key[2] = reader_key ^ 362436069u;
    cipher->key[3] = client_key ^ 123456789u;
}

void cipher_crypt(cipher_t *cipher, uint8_t *data, unsigned length)
{
    for (unsigned i = 0; i < length; i++) {
        unsigned low = i & 3u;
        if (low == 0) {
            uint32_t key1 = cipher->key[0];
            uint32_t key4 = cipher->key[3];
            uint32_t key4new = (key4 << 11) ^ key4;
            cipher->key[3] = cipher->key[2];
            cipher->key[2] = cipher->key[1];
            cipher->key[1] = key1;
            cipher->key[0] = (((key1 >> 11) ^ key4new) >> 8) ^ key4new ^ key1;
        }
        data[i] ^= (uint8_t)(cipher->key[0] >> ((3u - low) << 3));
    }
}

uint16_t cipher_crc_ccitt(const uint8_t *data, unsigned length)
{
    uint16_t crc = 0;
    for (unsigned i = 0; i < length; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for (unsigned bit = 0; bit < 8; bit++) {
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) : (uint16_t)(crc << 1);
        }
    }
    return crc;
}
