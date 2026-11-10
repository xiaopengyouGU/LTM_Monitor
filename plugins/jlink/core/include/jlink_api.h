#ifndef JLINK_API_H
#define JLINK_API_H

#include <QByteArray>
#include <QString>

#include "jlink_types.h"

class JLINK_CORE_EXPORT JLinkApi
{
public:
    enum Interface
    {
        Interface_JTAG = 0,
        Interface_SWD = 1
    };

    JLinkApi();
    ~JLinkApi();

    bool load(const QString &dllPath, QString *error = nullptr);
    bool open(QString *error = nullptr);
    void close();
    bool isLoaded() const;

    bool probe(const JLinkConfig &config, JLinkProbeInfo *info,
               QString *error = nullptr);
    bool flash(const JLinkConfig &config, const QString &hexPath,
               QString *error = nullptr);
    bool startRtt(const JLinkConfig &config, QString *error = nullptr);
    void stopRtt();
    int readRtt(int bufferIndex, char *buffer, int maxBytes,
                QString *error = nullptr);
    bool writeRtt(int bufferIndex, const QByteArray &data,
                  QString *error = nullptr);
    bool supportsRtt() const;

private:
    Q_DISABLE_COPY(JLinkApi)
    class Private;
    Private *pimpl = nullptr;
};

#endif // JLINK_API_H
