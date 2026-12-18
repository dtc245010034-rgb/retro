// Phan rieng cua cong tac: X25519 + LMK qua PSA (giong dock: firmware/retro/src/espnow.cpp keyGen/keyLmk).
// Dinh dang goi KHONG viet lai o day: espnmsg.h / espnmsg.cpp lay thang tu firmware/retro/src (xem build.sh).
// LMK = SHA-256(bi mat X25519 || "retro-espnow-v1")[0..15]. Khoa bi mat va LMK khong bao gio ra Serial.
#pragma once
#include <Arduino.h>
#include <psa/crypto.h>

struct Kx {
  psa_key_id_t key = 0;
  uint8_t pub[32] = {0};
  bool begin() {
    if (psa_crypto_init() != PSA_SUCCESS) return false;
    end();
    psa_key_attributes_t a = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&a, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_MONTGOMERY));
    psa_set_key_bits(&a, 255);
    psa_set_key_algorithm(&a, PSA_ALG_ECDH);
    psa_set_key_usage_flags(&a, PSA_KEY_USAGE_DERIVE);
    if (psa_generate_key(&a, &key) != PSA_SUCCESS) { key = 0; return false; }
    size_t n = 0;
    if (psa_export_public_key(key, pub, sizeof pub, &n) != PSA_SUCCESS || n != 32) { end(); return false; }
    return true;
  }
  void end() {
    if (key) { psa_destroy_key(key); key = 0; }
    memset(pub, 0, sizeof pub);
  }
  bool lmk(const uint8_t peerPub[32], uint8_t out[16]) {
    if (!key) return false;
    uint8_t sec[32]; size_t n = 0;
    if (psa_raw_key_agreement(PSA_ALG_ECDH, key, peerPub, 32, sec, sizeof sec, &n) != PSA_SUCCESS || n != 32) return false;
    uint8_t buf[32 + 15]; memcpy(buf, sec, 32); memcpy(buf + 32, "retro-espnow-v1", 15);
    uint8_t h[32]; size_t hn = 0;
    bool ok = psa_hash_compute(PSA_ALG_SHA_256, buf, sizeof buf, h, sizeof h, &hn) == PSA_SUCCESS;
    memcpy(out, h, 16);
    memset(sec, 0, sizeof sec); memset(buf, 0, sizeof buf); memset(h, 0, sizeof h);
    return ok;
  }
};
