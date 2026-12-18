// Spike chang 7: phan dung chung dock + cong tac. Ban sao giong het o spike_espnow_node/espn.h.
// Ghep: ca hai sinh cap khoa X25519, doi khoa cong khai qua goi khong ma hoa, tinh chung bi mat,
// LMK = SHA-256(bi mat || "retro-espnow-v1")[0..15]. Khoa LMK khong bao gio bay qua song.
#pragma once
#include <Arduino.h>
#include <psa/crypto.h>

enum : uint8_t { M_PAIR_REQ = 1, M_PAIR_OK = 2, M_SET = 3, M_STATE = 4, M_PING = 5, M_PONG = 6 };
struct __attribute__((packed)) Hdr { uint8_t ver = 1, type = 0; uint16_t seq = 0; };
struct __attribute__((packed)) PairMsg { Hdr h; uint8_t pub[32]; uint8_t ch; };       // REQ (cong tac) / OK (dock)
struct __attribute__((packed)) SetMsg { Hdr h; uint8_t on, color; };                  // dock -> cong tac
struct __attribute__((packed)) StateMsg { Hdr h; uint8_t on, color, why; };           // cong tac -> dock (why: 0 dinh ky, 1 nut, 2 lenh)

struct Kx {
  psa_key_id_t key = 0;
  uint8_t pub[32];
  bool begin() {
    if (psa_crypto_init() != PSA_SUCCESS) return false;
    psa_key_attributes_t a = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&a, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_MONTGOMERY));
    psa_set_key_bits(&a, 255);
    psa_set_key_algorithm(&a, PSA_ALG_ECDH);
    psa_set_key_usage_flags(&a, PSA_KEY_USAGE_DERIVE);
    if (key) psa_destroy_key(key);
    if (psa_generate_key(&a, &key) != PSA_SUCCESS) return false;
    size_t n = 0;
    return psa_export_public_key(key, pub, sizeof pub, &n) == PSA_SUCCESS && n == 32;
  }
  bool lmk(const uint8_t peerPub[32], uint8_t out[16]) {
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
