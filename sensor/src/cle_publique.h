#pragma once
// Clé publique des versions publiées (ECDSA P-256), la même que celle des radiateurs. La CI signe chaque firmware
// avec la clé privée gardée dans le secret GitHub SPA_CLE_SIGNATURE ; la mise à jour en ligne refuse tout fichier
// non signé par elle. Rien de secret ici : une clé publique ne permet que de vérifier.
static const char SPA_CLE_PUBLIQUE[] =
    "-----BEGIN PUBLIC KEY-----\n"
    "MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEr0ayN3xc+QGCNIFxRNtp5hBeF32X\n"
    "GjUt7hoa5PGuXR4Klry5jD0wdHG2SsSHe/7BsQ49fngkXwLDJaJJNWQj/w==\n"
    "-----END PUBLIC KEY-----\n";
