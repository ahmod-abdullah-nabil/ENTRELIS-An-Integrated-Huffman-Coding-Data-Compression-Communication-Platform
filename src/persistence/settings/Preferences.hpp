#pragma once

#include <QSettings>

namespace entrelis::preferences {

// Write only the setting the user changed. Two open stations share the store.
template<class T>
struct Option {
    const char* key;
    T fallback;

    // Read preference - use the local Qt settings store or the option's default.
    T operator()() const
    {
        return QSettings().value(key, QVariant::fromValue(fallback)).template value<T>();
    }

    // Save preference - write only this option; remove its override when reset to default.
    void set(const T& value) const
    {
        if (value == fallback) { QSettings().remove(key); }
        else { QSettings().setValue(key, QVariant::fromValue(value)); }
    }
};


inline const Option<QString> language{"appearance/language", QStringLiteral("en")};
inline const Option<bool> sampleOnStartup{"startup/showSample", false};
inline const Option<bool> logOnStartup{"startup/log", false};
inline const Option<int> startPage{"startup/initialPage", 0};
inline const Option<bool> verboseLog{"log/verbose", false};
inline const Option<int> logLimit{"log/visible", 120};
inline const Option<bool> autoBuild{"files/autoBuild", false};
inline const Option<QString> inputFolder{"files/input", {}};
inline const Option<QString> outputFolder{"files/output", {}};
inline const Option<QString> stationName{"network/label", {}};
inline const Option<bool> rememberPeer{"network/rememberPeer", false};
inline const Option<QString> peerAddress{"network/peer", QStringLiteral("127.0.0.1")};
inline const Option<int> peerPort{"network/port", 5000};
inline const Option<QVariantMap> shortcuts{"keyboard/shortcuts", {}};

inline QList<int> panelSizes(const QString& group)
{
    const auto values = QSettings().value("layout/" + group).toStringList();
    QList<int> sizes;
    for (const auto& value : values) {
        const int size = value.toInt();
        if (size < 0 || size > 65535) { return {}; }
        sizes.append(size);
    }
    return sizes;
}

inline void setPanelSizes(const QString& group, const QList<int>& sizes)
{
    const auto key = "layout/" + group;
    if (sizes.isEmpty()) {
        QSettings().remove(key);
        return;
    }
    QStringList values;
    for (int size : sizes) { values.append(QString::number(size)); }
    QSettings().setValue(key, values);
}

inline void rememberEndpoint(const QString& host, int port)
{
    if (!rememberPeer()) { return; }
    peerAddress.set(host.trimmed().isEmpty() ? peerAddress.fallback : host.trimmed());
    peerPort.set(port);
}

inline void forgetEndpoint()
{
    peerAddress.set(peerAddress.fallback);
    peerPort.set(peerPort.fallback);
}

} // namespace entrelis::preferences
