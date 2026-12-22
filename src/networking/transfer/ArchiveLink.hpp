#pragma once

#include "networking/security/SessionCipher.hpp"

#include <QByteArray>
#include <QObject>
#include <QString>

class QHostAddress;
class QTcpServer;
class QTcpSocket;
class QTimer;

namespace entrelis::networking {

class ArchiveLink final : public QObject
{
    Q_OBJECT

public:
    static constexpr qint64 maxArchiveBytes = 16 * 1024 * 1024;

    explicit ArchiveLink(QObject* parent = nullptr);
    bool listen(const QHostAddress& address, quint16 port);
    quint16 port() const;
    void stop();
    // With a password, transfers in both directions must be encrypted. New transfers use the latest value.
    void setPassword(const QString& password);
    void send(const QString& host, quint16 port, QByteArray archive);
    bool awaitingVerification(quint64 ticket) const;
    void acknowledge(quint64 ticket, bool verified);

signals:
    void message(const QString& text);
    void progress(bool incoming, qint64 bytes, qint64 total);
    void archiveArrived(quint64 ticket, const QByteArray& archive);
    void sent(bool verified, const QString& detail);

private:
    void acceptPeer();
    void readPeer();
    bool readHeader();
    void refuse(const QString& reason);
    void decryptFrame();
    void closeIncoming();
    void readResponse();
    void sealArchive(const QByteArray& peerSalt);
    void finishSend(bool verified, const QString& detail);

    QTcpServer* server_;
    QTimer* receiveTimeout_;
    QTimer* sendTimeout_;
    QTcpSocket* incoming_{};
    QTcpSocket* outgoing_{};
    QString password_;

    QByteArray frame_;
    qint64 expected_{};
    quint64 ticket_{};
    bool awaitingVerification_{};
    QString incomingPassword_;
    QByteArray incomingSalt_;
    std::optional<SessionCipher> incomingCipher_;

    QByteArray archive_;
    QString outgoingPassword_;
    QByteArray outgoingSalt_;
    bool sealing_{};
    std::optional<SessionCipher> outgoingCipher_;
};

} // namespace entrelis::networking
