#include "application/services/StationFiles.hpp"
#include "networking/security/SessionCipher.hpp"
#include "networking/transfer/ArchiveLink.hpp"

#include <algorithm>
#include <QFile>
#include <QHostAddress>
#include <QNetworkProxy>
#include <QScopeGuard>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

using entrelis::networking::ArchiveLink;
using entrelis::networking::SessionCipher;
namespace station = entrelis::application;

class DuplexTest final : public QObject
{
    Q_OBJECT

private slots:
    void directConnectionAndProbe()
    {
        const auto original = QNetworkProxy::applicationProxy();
        const auto restore = qScopeGuard([original] { QNetworkProxy::setApplicationProxy(original); });
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpCachingProxy, "127.0.0.1", 1));
        const auto lan = qEnvironmentVariable("ENTRELIS_TEST_LOCAL_IPV4");
        const auto host = lan.isEmpty() ? QStringLiteral("127.0.0.1") : lan;
        ArchiveLink sender, receiver;
        QSignalSpy tested(&sender, &ArchiveLink::tested);
        QSignalSpy sent(&sender, &ArchiveLink::sent);
        QSignalSpy arrived(&receiver, &ArchiveLink::archiveArrived);
        QSignalSpy received(&receiver, &ArchiveLink::message);
        QVERIFY(!receiver.listen(QHostAddress("192.0.2.42"), 0));
        QVERIFY(received.last().first().toString().contains("this computer"));
        if (lan.isEmpty()) {
            QVERIFY(receiver.listen(QHostAddress::LocalHost, 0));
        } else {
            const auto addresses = ArchiveLink::localAddresses();
            QVERIFY(std::any_of(addresses.begin(), addresses.end(), [&](const auto& item) {
                return item.ip == lan && !item.adapter.isEmpty();
            }));
            QVERIFY(receiver.listen(QHostAddress::AnyIPv4, 5000));
            QCOMPARE(receiver.port(), 5000);
        }
        sender.testPeer("0.0.0.0", receiver.port());
        QCOMPARE(tested.size(), 1);
        QVERIFY(!tested.last().first().toBool());
        sender.testPeer(lan.isEmpty() ? QStringLiteral("localhost") : host, receiver.port());
        QTRY_COMPARE(tested.size(), 2);
        QVERIFY(tested.last().first().toBool());
        QVERIFY(arrived.isEmpty() && sent.isEmpty());
        const auto archive = station::archivePreview(*station::sampleReport());
        for (bool legacy : {false, true}) {
            sender.send(host, receiver.port(), archive, legacy);
            QTRY_COMPARE(arrived.size(), 1);
            const auto event = arrived.takeFirst();
            QCOMPARE(station::verifyReceived(event.at(1).toByteArray()).preview, station::sampleText());
            receiver.acknowledge(event.first().toULongLong(), true);
            QTRY_COMPARE(sent.size(), 1);
            QVERIFY(sent.takeFirst().first().toBool());
        }
        const auto port = receiver.port();
        receiver.stop();
        sender.testPeer(host, port);
        QTRY_COMPARE_WITH_TIMEOUT(tested.size(), 3, 9000);
        QVERIFY(!tested.last().first().toBool());
    }

    void selfDelivery()
    {
        ArchiveLink stationLink;
        QVERIFY(stationLink.listen(QHostAddress::AnyIPv4, 0));
        QSignalSpy sent(&stationLink, &ArchiveLink::sent);
        QSignalSpy arrived(&stationLink, &ArchiveLink::archiveArrived);
        const auto archive = station::archivePreview(*station::sampleReport());
        for (bool encrypted : {false, true}) {
            if (encrypted && !SessionCipher::available()) { continue; }
            if (encrypted) { stationLink.setPassword("local test passphrase"); }
            stationLink.send("127.0.0.1", stationLink.port(), archive);
            QTRY_COMPARE(arrived.size(), 1);
            const auto event = arrived.takeFirst();
            QCOMPARE(station::verifyReceived(event.at(1).toByteArray()).preview, station::sampleText());
            stationLink.acknowledge(event.first().toULongLong(), true);
            QTRY_COMPARE(sent.size(), 1);
            QVERIFY(sent.takeFirst().first().toBool());
        }
    }

    void incompatiblePeerGetsNoArchive()
    {
        QTcpServer other;
        QVERIFY(other.listen(QHostAddress::LocalHost));
        ArchiveLink sender;
        QSignalSpy sent(&sender, &ArchiveLink::sent);
        sender.send("127.0.0.1", other.serverPort(), station::archivePreview(*station::sampleReport()));
        QTRY_VERIFY(other.hasPendingConnections());
        auto* socket = other.nextPendingConnection();
        QTRY_COMPARE(socket->bytesAvailable(), 8);
        QCOMPARE(socket->readAll(), QByteArray("ETQ1SEND"));
        socket->write("HTTP/1.1 400 Bad Request");
        QTRY_COMPARE(sent.size(), 1);
        QVERIFY(!sent.first().first().toBool());
        QVERIFY(sent.first().at(1).toString().contains("incompatible"));
        QCOMPARE(socket->bytesAvailable(), 0);
    }

    void unresponsiveServiceTimesOut()
    {
        QTcpServer silent;
        QVERIFY(silent.listen(QHostAddress::LocalHost));
        ArchiveLink sender;
        QSignalSpy tested(&sender, &ArchiveLink::tested);
        sender.testPeer("127.0.0.1", silent.serverPort());
        QTRY_VERIFY(silent.hasPendingConnections());
        QTRY_COMPARE_WITH_TIMEOUT(tested.size(), 1, 10000);
        QVERIFY(!tested.first().first().toBool());
        QVERIFY(tested.first().at(1).toString().contains("handshake timed out"));
    }

    void corruptArchiveIsNotConfirmed()
    {
        ArchiveLink sender, receiver;
        QVERIFY(receiver.listen(QHostAddress::LocalHost, 0));
        QSignalSpy arrived(&receiver, &ArchiveLink::archiveArrived);
        QSignalSpy sent(&sender, &ArchiveLink::sent);
        auto archive = station::archivePreview(*station::sampleReport());
        archive[24] ^= 1; // Stored CRC32
        sender.send("127.0.0.1", receiver.port(), archive);
        QTRY_COMPARE(arrived.size(), 1);
        QVERIFY_EXCEPTION_THROWN(station::verifyReceived(arrived.first().at(1).toByteArray()), std::exception);
        receiver.acknowledge(arrived.first().first().toULongLong(), false);
        QTRY_COMPARE(sent.size(), 1);
        QVERIFY(!sent.first().first().toBool());
    }

    void simultaneousTransfers_data()
    {
        QTest::addColumn<QString>("password");
        QTest::newRow("plain") << QString{};
        if (SessionCipher::available()) { QTest::newRow("encrypted") << QStringLiteral("north & south \u09b8"); }
    }

    void simultaneousTransfers()
    {
        QFETCH(QString, password);
        ArchiveLink first, second;
        first.setPassword(password);
        second.setPassword(password);
        QVERIFY(first.listen(QHostAddress::LocalHost, 0));
        QVERIFY(second.listen(QHostAddress::LocalHost, 0));
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto source = folder.filePath("bytes.dat");
        const auto target = folder.filePath("bytes.huf");
        QByteArray bytes;
        for (int i = 0; i < 256; ++i) { bytes.append(char(i)); }
        bytes = bytes.repeated(1025);
        QFile file(source);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
        file.close();
        station::encodeFile(source, target);
        const auto binary = station::readArchiveForTransfer(target, ArchiveLink::maxArchiveBytes);
        const auto sample = station::archivePreview(*station::sampleReport());
        QSignalSpy sentA(&first, &ArchiveLink::sent);
        QSignalSpy sentB(&second, &ArchiveLink::sent);
        QSignalSpy arrivedA(&first, &ArchiveLink::archiveArrived);
        QSignalSpy arrivedB(&second, &ArchiveLink::archiveArrived);
        first.send("127.0.0.1", second.port(), binary);
        second.send("127.0.0.1", first.port(), sample);
        QTRY_COMPARE(arrivedA.size(), 1);
        QTRY_COMPARE(arrivedB.size(), 1);
        QVERIFY(sentA.isEmpty() && sentB.isEmpty());
        const auto a = station::verifyReceived(arrivedA.first().at(1).toByteArray());
        const auto b = station::verifyReceived(arrivedB.first().at(1).toByteArray());
        QCOMPARE(a.preview, station::sampleText());
        QCOMPARE(b.report->uniqueSymbols(), 256u);
        QCOMPARE(station::readPrefix(b.recoveredPath, bytes.size() + 1), bytes);
        first.acknowledge(arrivedA.first().at(0).toULongLong(), true);
        second.acknowledge(arrivedB.first().at(0).toULongLong(), true);
        QTRY_COMPARE(sentA.size(), 1);
        QTRY_COMPARE(sentB.size(), 1);
        QVERIFY(sentA.first().at(0).toBool() && sentB.first().at(0).toBool());
    }

    void rejectsOversizedFrameAndRecovers()
    {
        ArchiveLink receiver;
        QVERIFY(receiver.listen(QHostAddress::LocalHost, 0));
        QSignalSpy arrived(&receiver, &ArchiveLink::archiveArrived);
        QTcpSocket peer;
        peer.connectToHost(QHostAddress::LocalHost, receiver.port());
        QTRY_COMPARE(peer.state(), QAbstractSocket::ConnectedState);
        peer.write("ETS1\x01\x00\x00\x01", 8);
        QTRY_COMPARE(peer.bytesAvailable(), 1);
        QCOMPARE(peer.readAll(), QByteArray(1, '\0'));
        QVERIFY(arrived.isEmpty());
        ArchiveLink sender;
        sender.send("127.0.0.1", receiver.port(), station::archivePreview(*station::sampleReport()));
        QTRY_COMPARE(arrived.size(), 1);
        receiver.acknowledge(arrived.first().at(0).toULongLong(), true);
    }

    void carriesMessages()
    {
        const auto text = QStringLiteral("The train is on time. \u09a7\u09a8\u09cd\u09af\u09ac\u09be\u09a6");
        const auto archive = station::archivePreview(*station::encodeMessage(text));
        const auto result = station::verifyReceived(archive);
        QVERIFY(result.message == text);
        QVERIFY(result.report->originalName.empty());
        QVERIFY(!station::verifyReceived(station::archivePreview(*station::sampleReport())).message);
        QVERIFY_THROWS_EXCEPTION(std::length_error, station::encodeMessage(QString(64 * 1024 + 1, QLatin1Char('a'))));
    }

    void cipherDetectsChanges()
    {
        if (!SessionCipher::available()) { QSKIP("Encryption is not available on this platform"); }
        const QByteArray salt(32, 's');
        const SessionCipher cipher("secret", salt);
        const QByteArray text("meet at the bridge");
        const auto sealed = cipher.seal(text, "a");
        QCOMPARE(sealed.size(), text.size() + SessionCipher::overhead);
        QVERIFY(!sealed.contains("bridge"));
        QVERIFY(sealed != cipher.seal(text, "a"));
        QVERIFY(SessionCipher("secret", salt).open(sealed, "a") == text);
        QVERIFY(!cipher.open(sealed, "b"));
        QVERIFY(!SessionCipher("Secret", salt).open(sealed, "a"));
        QVERIFY(!SessionCipher("secret", QByteArray(32, 't')).open(sealed, "a"));
        for (const auto offset : {qsizetype(0), qsizetype(12), sealed.size() - 1}) {
            auto altered = sealed;
            altered[offset] = char(altered[offset] ^ 1);
            QVERIFY(!cipher.open(altered, "a"));
        }
        QVERIFY(!cipher.open(sealed.first(20), "a"));
    }

    void refusesMismatchedPasswords_data()
    {
        QTest::addColumn<QString>("sending");
        QTest::addColumn<QString>("receiving");
        QTest::newRow("different") << "north" << "south";
        QTest::newRow("receiver has none") << "north" << "";
        QTest::newRow("sender has none") << "" << "south";
    }

    void refusesMismatchedPasswords()
    {
        if (!SessionCipher::available()) { QSKIP("Encryption is not available on this platform"); }
        QFETCH(QString, sending);
        QFETCH(QString, receiving);
        ArchiveLink sender, receiver;
        sender.setPassword(sending);
        receiver.setPassword(receiving);
        QVERIFY(receiver.listen(QHostAddress::LocalHost, 0));
        QSignalSpy sent(&sender, &ArchiveLink::sent);
        QSignalSpy arrived(&receiver, &ArchiveLink::archiveArrived);
        const auto archive = station::archivePreview(*station::sampleReport());
        sender.send("127.0.0.1", receiver.port(), archive);
        QTRY_COMPARE(sent.size(), 1);
        QVERIFY(!sent.first().at(0).toBool());
        QVERIFY(arrived.isEmpty());

        // The same stations recover once the passwords match.
        sender.setPassword(receiving);
        sender.send("127.0.0.1", receiver.port(), archive);
        QTRY_COMPARE(arrived.size(), 1);
        QCOMPARE(arrived.first().at(1).toByteArray(), archive);
        receiver.acknowledge(arrived.first().at(0).toULongLong(), true);
        QTRY_COMPARE(sent.size(), 2);
        QVERIFY(sent.last().at(0).toBool());
    }

    void encryptedTransferCannotBeReadReplayedOrFaked()
    {
        if (!SessionCipher::available()) { QSKIP("Encryption is not available on this platform"); }
        // An eavesdropper without the password poses as the receiver.
        QTcpServer eavesdropper;
        QVERIFY(eavesdropper.listen(QHostAddress::LocalHost));
        ArchiveLink sender;
        sender.setPassword("shared");
        QSignalSpy sent(&sender, &ArchiveLink::sent);
        const auto archive = station::archivePreview(*station::sampleReport());
        sender.send("127.0.0.1", eavesdropper.serverPort(), archive);
        QTRY_VERIFY(eavesdropper.hasPendingConnections());
        auto* tap = eavesdropper.nextPendingConnection();
        QTRY_COMPARE(tap->bytesAvailable(), 8);
        QCOMPARE(tap->readAll(), QByteArray("ETQ1SEND"));
        tap->write("ETR1ETS2");
        QTRY_COMPARE(tap->bytesAvailable(), 24);
        const auto header = tap->readAll();
        QVERIFY(header.startsWith("ETS2"));
        tap->write(QByteArray(16, 'x'));
        QTRY_COMPARE(tap->bytesAvailable(), archive.size() + SessionCipher::overhead);
        const auto body = tap->readAll();
        QVERIFY(!body.contains("ENTR") && !body.contains("sample.txt"));
        tap->write(QByteArray(29, '\x01'));
        QTRY_COMPARE(sent.size(), 1);
        QVERIFY(!sent.first().at(0).toBool());

        ArchiveLink receiver;
        receiver.setPassword("shared");
        QVERIFY(receiver.listen(QHostAddress::LocalHost, 0));
        QSignalSpy arrived(&receiver, &ArchiveLink::archiveArrived);
        QTcpSocket replay;
        replay.connectToHost(QHostAddress::LocalHost, receiver.port());
        QTRY_COMPARE(replay.state(), QAbstractSocket::ConnectedState);
        replay.write(header);
        QTRY_COMPARE(replay.bytesAvailable(), 16);
        replay.readAll();
        replay.write(body);
        QTRY_COMPARE(replay.bytesAvailable(), 1);
        QCOMPARE(replay.readAll(), QByteArray(1, '\0'));
        QVERIFY(arrived.isEmpty());
    }
};

QTEST_GUILESS_MAIN(DuplexTest)
#include "DuplexTest.moc"
