#pragma once
#include <string>

typedef struct ssl_ctx_st SSL_CTX;
typedef struct ssl_st SSL;

namespace general::net {

std::string randomBytes(std::size_t count);
std::string sha256(const std::string& data);
// A slow hash with its own salt, for passwords.
std::string hashPassword(const std::string& password);
bool checkPassword(const std::string& password, const std::string& hash);
bool sameSecret(const std::string& a, const std::string& b);  // in constant time

// The server's key and the certificate it signed itself, both in PEM.
struct Identity {
  std::string key, certificate;
};
Identity makeIdentity();
void useIdentity(SSL_CTX* context, const Identity& identity);

// What players compare to be sure of the server: SHA-256 of its certificate, 43 characters.
std::string fingerprintOf(const Identity& identity);
std::string peerFingerprint(SSL* ssl);  // empty if there is none
bool isFingerprint(const std::string& text);

}  // namespace general::net
