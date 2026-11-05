#include "jlink_worker.h"

#include "jlink_api.h"

#include <QFileInfo>

class JLinkWorker::Private
{
public:
    explicit Private(JLinkWorker *owner) : owner(owner) {}

    QString log(const JLinkProbeInfo &info) const;

    JLinkWorker *owner = nullptr;
    bool busy = false;
};

QString JLinkWorker::Private::log(const JLinkProbeInfo &info) const
{
    QStringList lines;
    if (!info.serialNumber.isEmpty())
        lines << QStringLiteral("J-Link S/N: %1").arg(info.serialNumber);
    if (!info.hardwareVersion.isEmpty())
        lines << QStringLiteral("Hardware version: %1").arg(info.hardwareVersion);
    if (!info.targetDevice.isEmpty())
        lines << QStringLiteral("Target device: %1").arg(info.targetDevice);
    if (!info.coreName.isEmpty())
        lines << QStringLiteral("Core family: %1").arg(info.coreName);
    if (info.idcode != 0)
        lines << QStringLiteral("IDCODE: 0x%1")
                     .arg(formatJLinkIdCode(info.idcode));
    return lines.join(QLatin1Char('\n'));
}

JLinkWorker::JLinkWorker(QObject *parent)
    : QObject(parent), pimpl(new Private(this))
{
}

JLinkWorker::~JLinkWorker()
{
    delete pimpl;
}

void JLinkWorker::probe(const JLinkConfig &config)
{
    if (pimpl->busy) {
        emit probeFinished(false, {}, QStringLiteral("J-Link 正在执行其他操作"), {});
        return;
    }

    pimpl->busy = true;
    JLinkApi api;
    JLinkProbeInfo info;
    QString error;
    const bool success = api.probe(config, &info, &error);
    pimpl->busy = false;
    emit probeFinished(
        success, info,
        success ? QStringLiteral("J-Link 连接成功") : error,
        pimpl->log(info));
}

void JLinkWorker::flash(const JLinkConfig &config, const QString &hexPath)
{
    if (pimpl->busy) {
        emit flashFinished(false, QStringLiteral("J-Link 正在执行其他操作"), {});
        return;
    }
    const QFileInfo hex(hexPath);
    if (!hex.isFile()
        || hex.suffix().compare(QStringLiteral("hex"), Qt::CaseInsensitive) != 0) {
        emit flashFinished(false, QStringLiteral("请选择有效的 HEX 文件"), {});
        return;
    }

    pimpl->busy = true;
    JLinkApi api;
    QString error;
    const bool success = api.flash(config, hex.absoluteFilePath(), &error);
    pimpl->busy = false;
    emit flashFinished(success,
                       success ? QStringLiteral("HEX 烧录成功") : error,
                       success ? QStringLiteral("Download / reset / run OK")
                               : QStringLiteral("HEX 烧录失败：%1").arg(error));
}

void JLinkWorker::stop()
{
}
