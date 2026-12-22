#pragma once

#include <QByteArray>
#include <QString>

#include <optional>

namespace entrelis::networking {

// AES-256-GCM with a key derived from a shared password. Uses the cryptography built into Windows.
class SessionCipher
{
public:
    // A random nonce before the ciphertext and an authentication tag after it.
    static constexpr qsizetype overhead = 12 + 16;

    static bool available() noexcept;
    static QByteArray randomBytes(qsizetype count);

    // Deliberately slow, to make guessing passwords expensive. Construct it on a worker thread.
    SessionCipher(const QString& password, const QByteArray& salt);

    // The context names the purpose of the data. Sealed data opens only under the same context.
    QByteArray seal(const QByteArray& plaintext, const QByteArray& context) const;
    std::optional<QByteArray> open(const QByteArray& sealed, const QByteArray& context) const;

private:
    QByteArray key_;
};

} // namespace entrelis::networking
