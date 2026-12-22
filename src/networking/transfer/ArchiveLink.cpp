#include "ArchiveLink.hpp"

#include <QHostAddress>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QtConcurrentRun>
#include <QtEndian>

#include <algorithm>
#include <utility>

namespace entrelis::networking {
namespace {
constexpr qsizetype headerSize = 8;
constexpr qsizetype saltSize = 16;
constexpr qint64 minArchiveBytes = 32;
constexpr int timeoutMs = 30000;
constexpr char accepted = '\x01';
constexpr char rejected = '\x00';
constexpr auto plainMagic = "ETS1";
constexpr auto encryptedMagic = "ETS2";
// Separate contexts stop one kind of sealed data from being passed off as the other.
constexpr auto archiveContext = "ENTRELIS archive";
constexpr auto resultContext = "ENTRELIS result";

struct SealedFrame
{
    SessionCipher cipher;
    QByteArray bytes;
};

// Runs on a worker thread. An empty result means a wrong password, altered data or a system failure.
template<class Work>
QFuture<std::optional<SealedFrame>> runCipher(const QString& password, const QByteArray& salt, Work work)
{
    return QtConcurrent::run([=]() -> std::optional<SealedFrame> {
        try {
            const SessionCipher cipher(password, salt);
            const std::optional<QByteArray> bytes = work(cipher);
            if (bytes) { return SealedFrame{cipher, *bytes}; }
        } catch (const std::exception&) {}
        return {};
    });
}
}

ArchiveLink::ArchiveLink(QObject* parent)
    : QObject(parent), server_(new QTcpServer(this)), receiveTimeout_(new QTimer(this)), sendTimeout_(new QTimer(this))
{
    server_->setMaxPendingConnections(1);
    for (auto* timer : {receiveTimeout_, sendTimeout_}) {
        timer->setSingleShot(true);
        timer->setInterval(timeoutMs);
    }
    connect(server_, &QTcpServer::newConnection, this, &ArchiveLink::acceptPeer);
    connect(server_, &QTcpServer::acceptError, this, [this] { emit message(server_->errorString()); });
    connect(receiveTimeout_, &QTimer::timeout, this, [this] {
        emit message(tr("Incoming transfer timed out."));
        closeIncoming();
    });
    connect(sendTimeout_, &QTimer::timeout, this, [this] { finishSend(false, tr("Peer timed out.")); });
}

bool ArchiveLink::listen(const QHostAddress& address, quint16 port)
{
    if (server_->listen(address, port)) { return true; }
    emit message(tr("Listening failed: %1").arg(server_->errorString()));
    return false;
}

quint16 ArchiveLink::port() const { return server_->serverPort(); }

void ArchiveLink::stop()
{
    server_->close();
    closeIncoming();
}

void ArchiveLink::setPassword(const QString& password) { password_ = password; }

void ArchiveLink::acceptPeer()
{
    while (server_->hasPendingConnections()) {
        auto* peer = server_->nextPendingConnection();
        if (incoming_) {
            peer->abort();
            peer->deleteLater();
            continue;
        }
        incoming_ = peer;
        ++ticket_;
        incomingPassword_ = password_;
        peer->setReadBufferSize(64 * 1024);
        connect(peer, &QTcpSocket::readyRead, this, &ArchiveLink::readPeer);
        connect(peer, &QTcpSocket::disconnected, this, [this] {
            if (!awaitingVerification_) { emit message(tr("Peer disconnected before completing the frame.")); }
            closeIncoming();
        });
        receiveTimeout_->start();
        readPeer();
    }
}

bool ArchiveLink::readHeader()
{
    const auto fill = [this](qsizetype size) {
        if (frame_.size() < size) { frame_.append(incoming_->read(size - frame_.size())); }
        return frame_.size() >= size;
    };
    if (!fill(headerSize)) { return false; }
    const bool encrypted = frame_.startsWith(encryptedMagic);
    const auto overhead = encrypted ? SessionCipher::overhead : 0;
    const qint64 size = qFromBigEndian<quint32>(frame_.constData() + 4);
    if ((!encrypted && !frame_.startsWith(plainMagic)) || size < minArchiveBytes + overhead || size > maxArchiveBytes + overhead) {
        refuse(tr("Rejected unsupported transfer header or archive size."));
        return false;
    }
    if (encrypted == incomingPassword_.isEmpty()) {
        refuse(encrypted ? tr("Rejected an encrypted transfer. Enter the shared password to receive it.")
                         : tr("Rejected an unencrypted transfer because this station has a password."));
        return false;
    }
    if (encrypted) {
        if (!fill(headerSize + saltSize)) { return false; }
        const auto peerSalt = frame_.sliced(headerSize);
        // Our own salt coming back means someone is reflecting this station's transfer to itself.
        if (peerSalt == outgoingSalt_) {
            refuse(tr("Rejected a reflected transfer."));
            return false;
        }
        const auto salt = SessionCipher::randomBytes(saltSize);
        incomingSalt_ = peerSalt + salt;
        incoming_->write(salt);
    }
    expected_ = size;
    frame_.clear();
    return true;
}

void ArchiveLink::refuse(const QString& reason)
{
    emit message(reason);
    acknowledge(ticket_, false);
}

void ArchiveLink::readPeer()
{
    if (!incoming_ || (!expected_ && !readHeader())) { return; }
    if (incoming_->bytesAvailable() > expected_ - frame_.size() || awaitingVerification_) {
        refuse(tr("Rejected bytes beyond the declared archive length."));
        return;
    }
    frame_.append(incoming_->readAll());
    const auto total = expected_ - (incomingSalt_.isEmpty() ? 0 : SessionCipher::overhead);
    emit progress(true, std::min<qint64>(frame_.size(), total), total);
    if (frame_.size() == expected_) {
        awaitingVerification_ = true;
        if (incomingSalt_.isEmpty()) { emit archiveArrived(ticket_, frame_); }
        else { decryptFrame(); }
    }
}

void ArchiveLink::decryptFrame()
{
    runCipher(incomingPassword_, incomingSalt_, [sealed = std::exchange(frame_, {})](const SessionCipher& cipher) {
        return cipher.open(sealed, archiveContext);
    }).then(this, [this, ticket = ticket_](const std::optional<SealedFrame>& opened) {
        if (!awaitingVerification(ticket)) { return; }
        if (!opened) {
            refuse(tr("Rejected an encrypted transfer. The passwords differ or the data was altered."));
            return;
        }
        incomingCipher_ = opened->cipher;
        emit archiveArrived(ticket, opened->bytes);
    });
}

bool ArchiveLink::awaitingVerification(quint64 ticket) const
{
    return incoming_ && awaitingVerification_ && ticket == ticket_;
}

void ArchiveLink::acknowledge(quint64 ticket, bool verified)
{
    if (!incoming_ || ticket != ticket_) { return; }
    auto* peer = std::exchange(incoming_, nullptr);
    peer->disconnect(this);
    QByteArray status(1, verified ? accepted : rejected);
    if (incomingCipher_) { status = incomingCipher_->seal(status, resultContext); }
    closeIncoming();
    connect(peer, &QTcpSocket::disconnected, peer, &QObject::deleteLater);
    if (peer->write(status) == status.size()) {
        peer->disconnectFromHost();
    } else {
        emit message(tr("Unable to send the verification result: %1").arg(peer->errorString()));
        peer->abort();
        peer->deleteLater();
    }
}

void ArchiveLink::closeIncoming()
{
    receiveTimeout_->stop();
    if (incoming_) {
        auto* peer = incoming_;
        incoming_ = nullptr;
        peer->disconnect(this);
        peer->abort();
        peer->deleteLater();
    }
    frame_.clear();
    expected_ = 0;
    awaitingVerification_ = false;
    incomingPassword_.clear();
    incomingSalt_.clear();
    incomingCipher_.reset();
}

void ArchiveLink::send(const QString& host, quint16 port, QByteArray archive)
{
    if (outgoing_) { emit message(tr("An outgoing transfer is already active.")); return; }
    if (host.trimmed().isEmpty() || port == 0 || archive.size() < minArchiveBytes || archive.size() > maxArchiveBytes) {
        emit sent(false, tr("Set a peer address and port, and choose a supported archive (up to 16 MiB)."));
        return;
    }
    auto* peer = new QTcpSocket(this);
    outgoing_ = peer;
    outgoingPassword_ = password_;
    outgoingSalt_ = password_.isEmpty() ? QByteArray{} : SessionCipher::randomBytes(saltSize);
    archive_ = std::move(archive);
    peer->setReadBufferSize(64);
    connect(peer, &QTcpSocket::connected, this, [this, peer] {
        const bool encrypted = !outgoingSalt_.isEmpty();
        QByteArray header(encrypted ? encryptedMagic : plainMagic);
        header.resize(headerSize);
        qToBigEndian(static_cast<quint32>(archive_.size() + (encrypted ? SessionCipher::overhead : 0)), header.data() + 4);
        header += outgoingSalt_;
        // An encrypted archive waits for the salt that makes this session's key unique.
        if (peer->write(header) != header.size() || (!encrypted && peer->write(archive_) != archive_.size())) {
            finishSend(false, peer->errorString());
        }
    });
    connect(peer, &QTcpSocket::bytesWritten, this, [this, size = qint64(archive_.size()),
            written = -qint64(headerSize + outgoingSalt_.size())](qint64 count) mutable {
        written += count;
        emit progress(false, std::clamp<qint64>(written, 0, size), size);
    });
    connect(peer, &QTcpSocket::readyRead, this, &ArchiveLink::readResponse);
    connect(peer, &QTcpSocket::disconnected, this, [this] {
        finishSend(false, outgoingSalt_.isEmpty()
            ? tr("Peer disconnected without verification. If it uses a password, enter the same one here.")
            : tr("Peer refused the encrypted transfer. Check that both stations use the same password."));
    });
    connect(peer, &QTcpSocket::errorOccurred, this, [this, peer](QAbstractSocket::SocketError error) {
        if (error != QAbstractSocket::RemoteHostClosedError) { finishSend(false, peer->errorString()); }
    });
    sendTimeout_->start();
    peer->connectToHost(host.trimmed(), port);
}

void ArchiveLink::readResponse()
{
    if (!outgoing_) { return; }
    const bool encrypted = !outgoingSalt_.isEmpty();
    if (encrypted && !sealing_) {
        // A refusal is shorter than a salt. The disconnection that follows reports it.
        if (outgoing_->bytesAvailable() >= saltSize) { sealArchive(outgoing_->read(saltSize)); }
        return;
    }
    if (encrypted && outgoing_->bytesAvailable() < 1 + SessionCipher::overhead) { return; }
    auto response = outgoing_->readAll();
    if (encrypted) {
        response = outgoingCipher_ ? outgoingCipher_->open(response, resultContext).value_or(QByteArray{}) : QByteArray{};
    }
    if (response.size() == 1 && response.front() == accepted && outgoing_->bytesToWrite() == 0) {
        finishSend(true, tr("Archive verified by the receiving station."));
    } else {
        finishSend(false, tr("Peer rejected the archive or returned an invalid response."));
    }
}

void ArchiveLink::sealArchive(const QByteArray& peerSalt)
{
    sealing_ = true;
    runCipher(outgoingPassword_, outgoingSalt_ + peerSalt, [archive = archive_](const SessionCipher& cipher) {
        return std::optional<QByteArray>(cipher.seal(archive, archiveContext));
    }).then(this, [this, peer = QPointer<QTcpSocket>(outgoing_)](const std::optional<SealedFrame>& sealed) {
        if (!peer || peer != outgoing_) { return; }
        if (!sealed) { finishSend(false, tr("Unable to encrypt the archive.")); return; }
        outgoingCipher_ = sealed->cipher;
        if (peer->write(sealed->bytes) != sealed->bytes.size()) { finishSend(false, peer->errorString()); }
    });
}

void ArchiveLink::finishSend(bool verified, const QString& detail)
{
    auto* peer = outgoing_;
    if (!peer) { return; }
    outgoing_ = nullptr;
    archive_.clear();
    outgoingPassword_.clear();
    outgoingSalt_.clear();
    outgoingCipher_.reset();
    sealing_ = false;
    sendTimeout_->stop();
    peer->disconnect(this);
    peer->abort();
    peer->deleteLater();
    emit sent(verified, detail);
}

} // namespace entrelis::networking
