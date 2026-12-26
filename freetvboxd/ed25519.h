#ifndef FREETVBOX_ED25519_H
#define FREETVBOX_ED25519_H

#include <stddef.h>
#include <stdint.h>

#define ED25519_PUBLIC_KEY_BYTES 32
#define ED25519_SIGNATURE_BYTES 64

int ed25519_verify(const uint8_t signature[ED25519_SIGNATURE_BYTES], const void *message,
  size_t size, const uint8_t public_key[ED25519_PUBLIC_KEY_BYTES]);

#endif
