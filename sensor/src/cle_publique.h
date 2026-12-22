#pragma once
// Clé publique des versions publiées (ECDSA P-256), propre au spa. La CI signe chaque firmware
// avec la clé privée gardée dans le secret GitHub SPA_CLE_SIGNATURE ; la mise à jour en ligne refuse tout fichier
// non signé par elle. Rien de secret ici : une clé publique ne permet que de vérifier.
static const char SPA_CLE_PUBLIQUE[] =
    "-----BEGIN PUBLIC KEY-----\n"
    "MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAE+zVdPxN1Kz6jHsPdz+TZ8cHghqqh\n"
    "ZNPgbT6E5PwRRZjFCmRq6b8QzYksYPF9F7gLCZBr6TCYt6aXs9rlBJkFdQ==\n"
    "-----END PUBLIC KEY-----\n";
