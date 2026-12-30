#include "SessionCipher.hpp"

#include <stdexcept>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#endif

namespace entrelis::networking {

#ifdef _WIN32
namespace {

constexpr qsizetype nonceSize = 12;
constexpr qsizetype tagSize = 16;
constexpr qsizetype keySize = 32;
constexpr ULONGLONG iterations = 600'000;
static_assert(SessionCipher::overhead == nonceSize + tagSize);

void require(NTSTATUS status, const char* failure)
{
    if (status < 0) { throw std::runtime_error(failure); }
}

UCHAR* output(QByteArray& bytes) { return reinterpret_cast<UCHAR*>(bytes.data()); }

// The Windows API declares its read-only inputs as mutable pointers.
UCHAR* input(const QByteArray& bytes) { return reinterpret_cast<UCHAR*>(const_cast<char*>(bytes.constData())); }

class AesKey
{
public:
    explicit AesKey(const QByteArray& key)
    {
        require(BCryptGenerateSymmetricKey(BCRYPT_AES_GCM_ALG_HANDLE, &handle_, nullptr, 0, input(key), ULONG(key.size()), 0),
            "Cannot prepare the encryption key");
    }
    ~AesKey() { BCryptDestroyKey(handle_); }
    AesKey(const AesKey&) = delete;
    AesKey& operator=(const AesKey&) = delete;
    BCRYPT_KEY_HANDLE get() const noexcept { return handle_; }

private:
    BCRYPT_KEY_HANDLE handle_{};
};

BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO modeInfo(UCHAR* nonce, UCHAR* tag, const QByteArray& context)
{
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
    BCRYPT_INIT_AUTH_MODE_INFO(info);
    info.pbNonce = nonce;
    info.cbNonce = ULONG(nonceSize);
    info.pbTag = tag;
    info.cbTag = ULONG(tagSize);
    info.pbAuthData = input(context);
    info.cbAuthData = ULONG(context.size());
    return info;
}

} // namespace

bool SessionCipher::available() noexcept { return true; }

QByteArray SessionCipher::randomBytes(qsizetype count)
{
    QByteArray result(count, Qt::Uninitialized);
    require(BCryptGenRandom(nullptr, output(result), ULONG(count), BCRYPT_USE_SYSTEM_PREFERRED_RNG),
        "Cannot generate random bytes");
    return result;
}

SessionCipher::SessionCipher(const QString& password, const QByteArray& salt) : key_(keySize, Qt::Uninitialized)
{
    // The same visible password can be typed as different code points on two keyboards.
    const auto secret = password.normalized(QString::NormalizationForm_C).toUtf8();
    require(BCryptDeriveKeyPBKDF2(BCRYPT_HMAC_SHA256_ALG_HANDLE, input(secret), ULONG(secret.size()), input(salt),
        ULONG(salt.size()), iterations, output(key_), ULONG(key_.size()), 0), "Cannot derive a key from the password");
}

// Optional transfer encryption - protect the network frame, not the on-disk HUF format.
QByteArray SessionCipher::seal(const QByteArray& plaintext, const QByteArray& context) const
{
    const AesKey key(key_);
    auto result = randomBytes(nonceSize);
    result.resize(plaintext.size() + overhead);
    auto* nonce = output(result);
    auto* body = nonce + nonceSize;
    auto info = modeInfo(nonce, body + plaintext.size(), context);
    ULONG written = 0;
    require(BCryptEncrypt(key.get(), input(plaintext), ULONG(plaintext.size()), &info, nullptr, 0,
        body, ULONG(plaintext.size()), &written, 0), "Cannot encrypt the transfer");
    return result;
}

// Encrypted receive - authenticate the frame before returning its decrypted bytes.
std::optional<QByteArray> SessionCipher::open(const QByteArray& sealed, const QByteArray& context) const
{
    if (sealed.size() < overhead) { return {}; }
    const AesKey key(key_);
    QByteArray result(sealed.size() - overhead, Qt::Uninitialized);
    auto* nonce = input(sealed);
    auto* body = nonce + nonceSize;
    auto info = modeInfo(nonce, body + result.size(), context);
    ULONG written = 0;
    if (BCryptDecrypt(key.get(), body, ULONG(result.size()), &info, nullptr, 0,
            output(result), ULONG(result.size()), &written, 0) < 0) {
        return {};
    }
    return result;
}

#else

namespace {
[[noreturn]] void unavailable() { throw std::runtime_error("Encrypted transfers are only available on Windows"); }
}

bool SessionCipher::available() noexcept { return false; }
QByteArray SessionCipher::randomBytes(qsizetype) { unavailable(); }
SessionCipher::SessionCipher(const QString&, const QByteArray&) { unavailable(); }
QByteArray SessionCipher::seal(const QByteArray&, const QByteArray&) const { unavailable(); }
std::optional<QByteArray> SessionCipher::open(const QByteArray&, const QByteArray&) const { unavailable(); }

#endif

} // namespace entrelis::networking
