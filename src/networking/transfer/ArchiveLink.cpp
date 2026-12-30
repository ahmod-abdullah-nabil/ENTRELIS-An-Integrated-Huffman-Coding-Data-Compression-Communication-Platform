#include "ArchiveLink.hpp"

#include <QHostAddress>
#include <QNetworkInterface>
#include <QNetworkProxy>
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
constexpr int connectMs = 7000;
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

// Local addresses - list network adapters for the listener address menu.
QList<ArchiveLink::LocalAddress> ArchiveLink::localAddresses()
{
    QList<LocalAddress> preferred, other;
    for (const auto& adapter : QNetworkInterface::allInterfaces()) {
        if (!adapter.flags().testFlag(QNetworkInterface::IsRunning) ||
            adapter.flags().testFlag(QNetworkInterface::IsLoopBack)) { continue; }
        const auto name = adapter.humanReadableName();
        const bool physical = adapter.type() == QNetworkInterface::Wifi ||
            (adapter.type() == QNetworkInterface::Ethernet && !name.startsWith("vEthernet")
             && !name.contains("VMware") && !name.contains("Virtual"));
        for (const auto& entry : adapter.addressEntries()) {
            const auto ip = entry.ip();
            if (ip.protocol() == QAbstractSocket::IPv4Protocol && !ip.isLinkLocal() && !ip.isLoopback()) {
                (physical ? preferred : other).append(LocalAddress{ip.toString(), name});
            }
        }
    }
    preferred.append(other);
    return preferred;
}

ArchiveLink::ArchiveLink(QObject* parent)
    : QObject(parent), server_(new QTcpServer(this)), receiveTimeout_(new QTimer(this)), sendTimeout_(new QTimer(this))
{
    server_->setProxy(QNetworkProxy::NoProxy);
    server_->setMaxPendingConnections(4);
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
    connect(sendTimeout_, &QTimer::timeout, this, [this] {
        if (!outgoing_) { return; }
        if (outgoing_->state() != QAbstractSocket::ConnectedState) {
            finishSend(false, tr("Connection timed out. Check the route, firewall and Wi-Fi client isolation."));
        } else if (negotiating_) {
            finishSend(false, tr("TCP connected but the ENTRELIS handshake timed out. Check the service and version."));
        } else {
            finishSend(false, tr("Transfer timed out before peer verification. Delivery is unconfirmed."));
        }
    });
}

// Start listening - bind the TCP server to the selected address and port.
bool ArchiveLink::listen(const QHostAddress& address, quint16 port)
{
    if (address.isNull() || address.isMulticast() || address == QHostAddress::Broadcast ||
        (!address.isLoopback() && address != QHostAddress::AnyIPv4 && address != QHostAddress::AnyIPv6 &&
         address != QHostAddress::Any && !QNetworkInterface::allAddresses().contains(address))) {
        emit message(tr("Listen address must belong to this computer. Use LAN or 0.0.0.0. Enter the other IP under Peer address."));
        return false;
    }
    if (server_->listen(address, port)) { return true; }
    emit message(server_->serverError() == QAbstractSocket::AddressInUseError
        ? tr("Port %1 is already in use. Choose a free port and update the other station.").arg(port)
        : tr("Listening failed on %1:%2: %3").arg(address.toString()).arg(port).arg(server_->errorString()));
    return false;
}

quint16 ArchiveLink::port() const { return server_->serverPort(); }

// Stop listening - stop accepting connections and close any incoming transfer.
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
            connect(peer, &QTcpSocket::disconnected, peer, &QObject::deleteLater);
            peer->write("BUSY");
            peer->disconnectFromHost();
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
    // TCP can split the header across reads; keep incomplete bytes until more arrive.
    const auto fill = [this](qsizetype size) {
        if (frame_.size() < size) { frame_.append(incoming_->read(size - frame_.size())); }
        return frame_.size() >= size;
    };
    if (!fill(headerSize)) { return false; }
    if (!negotiatedIncoming_ && (frame_ == "ETQ1TEST" || frame_ == "ETQ1SEND")) {
        const bool test = frame_.endsWith("TEST");
        frame_.clear();
        negotiatedIncoming_ = true;
        incoming_->write(incomingPassword_.isEmpty() ? "ETR1ETS1" : "ETR1ETS2");
        if (test) {
            auto* probe = std::exchange(incoming_, nullptr);
            probe->disconnect(this);
            closeIncoming();
            connect(probe, &QTcpSocket::disconnected, probe, &QObject::deleteLater);
            probe->disconnectFromHost();
            return false;
        }
        if (!fill(headerSize)) { return false; }
    }
    const bool encrypted = frame_.startsWith(encryptedMagic);
    const auto overhead = encrypted ? SessionCipher::overhead : 0;
    const qint64 size = qFromBigEndian<quint32>(frame_.constData() + 4);
    if (!encrypted && !frame_.startsWith(plainMagic)) {
        refuse(tr("Protocol mismatch. Expected an ENTRELIS TCP archive."));
        return false;
    }
    if (size < minArchiveBytes + overhead || size > maxArchiveBytes + overhead) {
        refuse(tr("Invalid frame length. Expected a 32-byte to 16 MiB archive."));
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
        if (peerSalt == outgoingSalt_ && !isSelfDelivery()) {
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

// Receive TCP frame - collect socket bytes before handing off the archive for verification.
void ArchiveLink::readPeer()
{
    if (!incoming_ || (!expected_ && !readHeader())) { return; }
    if (incoming_->bytesAvailable() > expected_ - frame_.size() || awaitingVerification_) {
        refuse(tr("Rejected bytes beyond the declared archive length."));
        return;
    }
    frame_.append(incoming_->readAll());
    const auto total = expected_ - (incomingSalt_.isEmpty() ? 0 : SessionCipher::overhead);
    // Account for all sealed-frame overhead before crediting archive bytes.
    const auto received = frame_.size() == expected_ ? total :
        std::max<qint64>(0, frame_.size() - (expected_ - total));
    emit progress(true, received, total);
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

bool ArchiveLink::isSelfDelivery() const
{
    // Only the two ends of the same local TCP connection may share our outgoing salt.
    return incoming_ && outgoing_ && outgoing_->state() == QAbstractSocket::ConnectedState &&
        incoming_->peerAddress() == outgoing_->localAddress() && incoming_->peerPort() == outgoing_->localPort() &&
        incoming_->localAddress() == outgoing_->peerAddress() && incoming_->localPort() == outgoing_->peerPort();
}

bool ArchiveLink::awaitingVerification(quint64 ticket) const
{
    return incoming_ && awaitingVerification_ && ticket == ticket_;
}

// Receiver acknowledgment - send the verification result back to the sender.
void ArchiveLink::acknowledge(quint64 ticket, bool verified)
{
    // A delayed verification result must not acknowledge a newer connection.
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
    negotiatedIncoming_ = false;
    awaitingVerification_ = false;
    incomingPassword_.clear();
    incomingSalt_.clear();
    incomingCipher_.reset();
}

// Test peer transport - start a protocol check without an archive payload.
void ArchiveLink::testPeer(const QString& host, quint16 port)
{
    startOutgoing(host, port, {}, true, false);
}

// Send over TCP - start an outgoing transfer for either a file or a message archive.
void ArchiveLink::send(const QString& host, quint16 port, QByteArray archive, bool legacy)
{
    startOutgoing(host, port, std::move(archive), false, legacy);
}

void ArchiveLink::startOutgoing(const QString& host, quint16 port, QByteArray archive, bool test, bool legacy)
{
    if (outgoing_) { emit message(tr("An outgoing transfer is already active.")); return; }
    const auto name = host.trimmed();
    const bool localhost = name.compare("localhost", Qt::CaseInsensitive) == 0;
    const QHostAddress ip = localhost ? QHostAddress(QHostAddress::LocalHost) : QHostAddress(name);
    auto* peer = new QTcpSocket(this);
    peer->setProxy(QNetworkProxy::NoProxy);
    outgoing_ = peer;
    testing_ = test;
    negotiating_ = !legacy;
    destination_ = tr("%1:%2").arg(name).arg(port);
    if (ip.isNull() || ip.isMulticast() || ip == QHostAddress::Broadcast ||
        ip == QHostAddress::AnyIPv4 || ip == QHostAddress::AnyIPv6 || !port ||
        (ip.protocol() == QAbstractSocket::IPv4Protocol && !localhost && name != ip.toString())) {
        finishSend(false, tr("Enter the peer's IP address and listening port. 0.0.0.0 is for listening only."));
        return;
    }
    if (!test && (archive.size() < minArchiveBytes || archive.size() > maxArchiveBytes)) {
        finishSend(false, tr("Choose a supported archive (32 bytes to 16 MiB)."));
        return;
    }
    outgoingPassword_ = password_;
    outgoingSalt_ = password_.isEmpty() ? QByteArray{} : SessionCipher::randomBytes(saltSize);
    archive_ = std::move(archive);
    peer->setReadBufferSize(64);
    pendingHeader_ = legacy ? 0 : headerSize;
    connect(peer, &QTcpSocket::connected, this, [this, peer] {
        if (!negotiating_) { writeFrame(); return; }
        sendTimeout_->start(connectMs);
        if (peer->write(testing_ ? "ETQ1TEST" : "ETQ1SEND") != headerSize) {
            finishSend(false, peer->errorString());
        }
    });
    connect(peer, &QTcpSocket::bytesWritten, this, [this, size = qint64(archive_.size()),
            written = qint64(0)](qint64 count) mutable {
        const auto control = std::min(count, pendingHeader_);
        pendingHeader_ -= control;
        written += count - control;
        if (written && !testing_) { emit progress(false, std::min(written, size), size); }
    });
    connect(peer, &QTcpSocket::readyRead, this, &ArchiveLink::readResponse);
    connect(peer, &QTcpSocket::disconnected, this, [this] {
        if (negotiating_) {
            finishSend(false, tr("No ENTRELIS handshake. Check the port or update the other station."));
            return;
        }
        finishSend(false, outgoingSalt_.isEmpty()
            ? tr("Peer disconnected before verification. Delivery is unconfirmed.")
            : tr("Peer refused the encrypted transfer. Check that both stations use the same password."));
    });
    connect(peer, &QTcpSocket::errorOccurred, this, [this, peer](QAbstractSocket::SocketError error) {
        switch (error) {
        case QAbstractSocket::RemoteHostClosedError: return;
        case QAbstractSocket::ConnectionRefusedError:
            finishSend(false, tr("Connection refused. Check Start listening, the bound address and peer port.")); return;
        case QAbstractSocket::NetworkError:
            finishSend(false, tr("Network error. Check the route and active adapter. %1").arg(peer->errorString())); return;
        case QAbstractSocket::SocketAccessError:
            finishSend(false, tr("Access denied. Check firewall and application permissions.")); return;
        default: finishSend(false, peer->errorString());
        }
    });
    sendTimeout_->start(connectMs);
    peer->connectToHost(ip, port);
}

void ArchiveLink::writeFrame()
{
    sendTimeout_->start(timeoutMs);
    const bool encrypted = !outgoingSalt_.isEmpty();
    QByteArray header(encrypted ? encryptedMagic : plainMagic);
    header.resize(headerSize);
    qToBigEndian(static_cast<quint32>(archive_.size() + (encrypted ? SessionCipher::overhead : 0)), header.data() + 4);
    header += outgoingSalt_;
    pendingHeader_ += header.size() + (encrypted ? SessionCipher::overhead : 0);
    if (outgoing_->write(header) != header.size() || (!encrypted && outgoing_->write(archive_) != archive_.size())) {
        finishSend(false, outgoing_->errorString());
    }
}

void ArchiveLink::readResponse()
{
    if (!outgoing_) { return; }
    if (negotiating_) {
        const auto reply = outgoing_->peek(headerSize);
        if (reply.startsWith("BUSY")) { finishSend(false, tr("Peer is busy receiving another transfer.")); return; }
        if (reply.size() < headerSize && (QByteArray("ETR1ETS1").startsWith(reply) ||
            QByteArray("ETR1ETS2").startsWith(reply) || QByteArray("BUSY").startsWith(reply))) { return; }
        if ((reply != "ETR1ETS1" && reply != "ETR1ETS2") || outgoing_->bytesAvailable() != headerSize) {
            finishSend(false, tr("TCP connected, but the service is incompatible. Check the port or update ENTRELIS."));
            return;
        }
        outgoing_->read(headerSize);
        if (reply.endsWith("2") != !outgoingPassword_.isEmpty()) {
            finishSend(false, tr("Encryption settings differ. Set the same password on both stations or clear both."));
            return;
        }
        if (testing_) {
            finishSend(true, outgoingPassword_.isEmpty() ? tr("ENTRELIS reachable. Plain TCP ready.")
                : tr("ENTRELIS reachable. Encrypted mode ready. Password checked during transfer."));
            return;
        }
        negotiating_ = false;
        writeFrame();
        return;
    }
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
        finishSend(false, tr("Verification failed. Peer rejected the archive or returned an invalid response."));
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
    const auto result = destination_ + QStringLiteral("  ·  ") + detail;
    if (std::exchange(testing_, false)) { emit tested(verified, result); }
    else { emit sent(verified, result); }
}

} // namespace entrelis::networking
