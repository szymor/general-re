#include "net/crypto.h"

#include <openssl/bio.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <vector>

namespace general::net {
namespace {

template <auto Free>
struct Freed {
  template <class T> void operator()(T* p) const { Free(p); }
};
using Key = std::unique_ptr<EVP_PKEY, Freed<EVP_PKEY_free>>;
using Certificate = std::unique_ptr<X509, Freed<X509_free>>;
using Memory = std::unique_ptr<BIO, Freed<BIO_free_all>>;

template <class T>
T need(T value) {
  if (!value) throw std::runtime_error("OpenSSL failed");
  return value;
}

unsigned char* raw(std::string& s) { return reinterpret_cast<unsigned char*>(s.data()); }
const unsigned char* raw(const std::string& s) { return reinterpret_cast<const unsigned char*>(s.data()); }

constexpr std::size_t kSalt = 16, kHash = 32;

std::string scrypt(const std::string& password, const std::string& salt) {
  std::string out(kHash, '\0');
  need(EVP_PBE_scrypt(password.data(), password.size(), raw(salt), salt.size(), 1 << 14, 8, 1, 64 * 1024 * 1024, raw(out), out.size()) == 1);
  return out;
}

std::string fingerprint(const X509* certificate) {
  std::string digest(EVP_MAX_MD_SIZE, '\0');
  unsigned size = 0;
  need(X509_digest(certificate, EVP_sha256(), raw(digest), &size) == 1);
  std::string text(64, '\0');
  text.resize(static_cast<std::size_t>(EVP_EncodeBlock(raw(text), raw(digest), static_cast<int>(size))));
  std::replace(text.begin(), text.end(), '+', '-');
  std::replace(text.begin(), text.end(), '/', '_');
  while (!text.empty() && text.back() == '=') text.pop_back();
  return text;
}

std::string contents(BIO* bio) {
  char* data = nullptr;
  const long size = BIO_get_mem_data(bio, &data);
  return std::string(data, static_cast<std::size_t>(size));
}

Certificate readCertificate(const Identity& identity) {
  const Memory bio(need(BIO_new_mem_buf(identity.certificate.data(), static_cast<int>(identity.certificate.size()))));
  return Certificate(need(PEM_read_bio_X509(bio.get(), nullptr, nullptr, nullptr)));
}

}  // namespace

std::string randomBytes(std::size_t count) {
  std::string out(count, '\0');
  need(RAND_bytes(raw(out), static_cast<int>(count)) == 1);
  return out;
}

std::string sha256(const std::string& data) {
  std::string out(32, '\0');
  unsigned size = 0;
  need(EVP_Digest(data.data(), data.size(), raw(out), &size, EVP_sha256(), nullptr) == 1);
  return out;
}

std::string hashPassword(const std::string& password) {
  const auto salt = randomBytes(kSalt);
  return salt + scrypt(password, salt);
}

bool checkPassword(const std::string& password, const std::string& hash) {
  return hash.size() == kSalt + kHash && sameSecret(scrypt(password, hash.substr(0, kSalt)), hash.substr(kSalt));
}

bool sameSecret(const std::string& a, const std::string& b) { return a.size() == b.size() && CRYPTO_memcmp(a.data(), b.data(), a.size()) == 0; }

Identity makeIdentity() {
  const Key key(need(EVP_EC_gen("P-256")));
  const Certificate certificate(need(X509_new()));
  X509_set_version(certificate.get(), 2);
  ASN1_INTEGER_set(X509_get_serialNumber(certificate.get()), 1);
  X509_gmtime_adj(X509_getm_notBefore(certificate.get()), -24L * 3600);
  // Its age means nothing, because clients know it by its fingerprint.
  X509_time_adj_ex(X509_getm_notAfter(certificate.get()), 365 * 50, 0, nullptr);
  X509_set_pubkey(certificate.get(), key.get());
  const std::unique_ptr<X509_NAME, Freed<X509_NAME_free>> name(need(X509_NAME_new()));
  X509_NAME_add_entry_by_txt(name.get(), "CN", MBSTRING_ASC, reinterpret_cast<const unsigned char*>("general-server"), -1, -1, 0);
  X509_set_subject_name(certificate.get(), name.get());
  X509_set_issuer_name(certificate.get(), name.get());
  need(X509_sign(certificate.get(), key.get(), EVP_sha256()));
  Identity identity;
  const Memory keyText(need(BIO_new(BIO_s_mem()))), certificateText(need(BIO_new(BIO_s_mem())));
  need(PEM_write_bio_PrivateKey(keyText.get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr) == 1);
  need(PEM_write_bio_X509(certificateText.get(), certificate.get()) == 1);
  identity.key = contents(keyText.get());
  identity.certificate = contents(certificateText.get());
  return identity;
}

void useIdentity(SSL_CTX* context, const Identity& identity) {
  const Memory bio(need(BIO_new_mem_buf(identity.key.data(), static_cast<int>(identity.key.size()))));
  const Key key(need(PEM_read_bio_PrivateKey(bio.get(), nullptr, nullptr, nullptr)));
  need(SSL_CTX_use_certificate(context, readCertificate(identity).get()) == 1);
  need(SSL_CTX_use_PrivateKey(context, key.get()) == 1);
  need(SSL_CTX_check_private_key(context) == 1);
}

std::string fingerprintOf(const Identity& identity) { return fingerprint(readCertificate(identity).get()); }

std::string peerFingerprint(SSL* ssl) {
  const Certificate certificate(SSL_get1_peer_certificate(ssl));
  return certificate ? fingerprint(certificate.get()) : std::string();
}

bool isFingerprint(const std::string& text) {
  return text.size() == 43 && std::all_of(text.begin(), text.end(), [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
  });
}

}  // namespace general::net
