#include "jlink_api.h"

#include <QFileInfo>

#include <cstring>
#include <memory>

#ifdef Q_OS_WIN
#  include <QLibrary>
#endif

namespace {

using OpenFn = const char *(*)();
using CloseFn = void (*)();
using ExecCommandFn = int (*)(const char *, char *, int);
using SelectInterfaceFn = int (*)(int);
using SetSpeedFn = void (*)(quint32);
using ConnectFn = int (*)();
using IsConnectedFn = int (*)();
using GetDeviceFamilyFn = int (*)();
using GetIdCodeFn = quint32 (*)();
using GetSerialNumberFn = quint32 (*)();
using GetHardwareVersionFn = int (*)();
using DownloadFileFn = int (*)(const char *, quint32);
using ResetFn = void (*)();
using GoFn = void (*)();
using RttControlFn = int (*)(int, void *);
using RttReadFn = int (*)(int, char *, int);
using RttWriteFn = int (*)(int, const char *, int);

enum {
    RttCmdStart = 0,
    RttCmdStop = 1
};

QString jlinkError(qlonglong code)
{
    switch (code) {
    case -256: return QStringLiteral("J-Link 未连接或连接中断");
    case -257: return QStringLiteral("J-Link 通信错误");
    case -258: return QStringLiteral("J-Link DLL 尚未打开");
    case -259: return QStringLiteral("目标板 VTref 异常");
    case -260: return QStringLiteral("无效句柄");
    case -261: return QStringLiteral("未找到可连接的 CPU");
    case -262: return QStringLiteral("当前 J-Link 不支持该功能");
    case -263: return QStringLiteral("J-Link 内存不足");
    case -264: return QStringLiteral("目标接口状态错误");
    case -265: return QStringLiteral("Flash 比较失败");
    case -266: return QStringLiteral("Flash 编程失败");
    case -267: return QStringLiteral("Flash 校验失败");
    case -268: return QStringLiteral("无法打开固件文件");
    case -269: return QStringLiteral("HEX 文件格式未知");
    case -270: return QStringLiteral("目标内存写入失败");
    default:   return QStringLiteral("J-Link 返回错误码 %1").arg(code);
    }
}

QString formatHardwareVersion(int version)
{
    if (version <= 0)
        return {};
    return QStringLiteral("V%1.%2")
        .arg(version / 10000)
        .arg((version % 10000) / 100, 2, 10, QLatin1Char('0'));
}

} // namespace

class JLinkApi::Private
{
public:
    bool resolve(QLibrary *library, QString *error);
    bool configure(const JLinkConfig &config, QString *error);
    bool run(const QString &function, int result, QString *error);

    std::unique_ptr<QLibrary> library;
    OpenFn open = nullptr;
    CloseFn close = nullptr;
    ExecCommandFn execCommand = nullptr;
    SelectInterfaceFn selectInterface = nullptr;
    SetSpeedFn setSpeed = nullptr;
    ConnectFn connect = nullptr;
    IsConnectedFn isConnected = nullptr;
    GetDeviceFamilyFn getDeviceFamily = nullptr;
    GetIdCodeFn getIdCode = nullptr;
    GetSerialNumberFn getSerialNumber = nullptr;
    GetHardwareVersionFn getHardwareVersion = nullptr;
    DownloadFileFn downloadFile = nullptr;
    ResetFn reset = nullptr;
    GoFn go = nullptr;
    RttControlFn rttControl = nullptr;
    RttReadFn rttRead = nullptr;
    RttWriteFn rttWrite = nullptr;
    bool opened = false;
    bool rttRunning = false;
};

bool JLinkApi::Private::resolve(QLibrary *loaded, QString *error)
{
#define RESOLVE_FN(member, name)                                                \
    member = reinterpret_cast<decltype(member)>(loaded->resolve(name));         \
    if (!member) {                                                              \
        *error = QStringLiteral("J-Link DLL 缺少导出函数 %1")                   \
                     .arg(QString::fromLatin1(name));                           \
        return false;                                                           \
    }

    RESOLVE_FN(open, "JLINKARM_Open")
    RESOLVE_FN(close, "JLINKARM_Close")
    RESOLVE_FN(execCommand, "JLINKARM_ExecCommand")
    RESOLVE_FN(selectInterface, "JLINKARM_TIF_Select")
    RESOLVE_FN(setSpeed, "JLINKARM_SetSpeed")
    RESOLVE_FN(connect, "JLINKARM_Connect")
    RESOLVE_FN(isConnected, "JLINKARM_IsConnected")
    RESOLVE_FN(getDeviceFamily, "JLINKARM_GetDeviceFamily")
    RESOLVE_FN(getIdCode, "JLINKARM_GetId")
    RESOLVE_FN(getSerialNumber, "JLINKARM_GetSN")
    RESOLVE_FN(getHardwareVersion, "JLINKARM_GetHardwareVersion")
    RESOLVE_FN(downloadFile, "JLINK_DownloadFile")
    RESOLVE_FN(reset, "JLINKARM_Reset")
    RESOLVE_FN(go, "JLINKARM_Go")
#undef RESOLVE_FN

    rttControl = reinterpret_cast<RttControlFn>(
        loaded->resolve("JLINK_RTTERMINAL_Control"));
    rttRead = reinterpret_cast<RttReadFn>(
        loaded->resolve("JLINK_RTTERMINAL_Read"));
    rttWrite = reinterpret_cast<RttWriteFn>(
        loaded->resolve("JLINK_RTTERMINAL_Write"));
    return true;
}

bool JLinkApi::Private::configure(const JLinkConfig &config, QString *error)
{
    const int interfaceType =
        config.interfaceName.compare(QStringLiteral("JTAG"), Qt::CaseInsensitive) == 0
            ? Interface_JTAG
            : Interface_SWD;
    if (selectInterface(interfaceType) < 0) {
        *error = QStringLiteral("无法选择 J-Link 调试接口");
        return false;
    }
    setSpeed(quint32(qMax(100, config.speedKhz)));

    char buffer[512] = {};
    const int result = execCommand(
        QStringLiteral("SuppressEmuUSBDialog").toLatin1().constData(),
        buffer, int(sizeof(buffer)));
    if (result < 0) {
        *error = jlinkError(result);
        return false;
    }
    if (!config.device.trimmed().isEmpty()) {
        const QByteArray command =
            QStringLiteral("device = %1").arg(config.device.trimmed())
                .toLatin1();
        const int deviceResult =
            execCommand(command.constData(), buffer, int(sizeof(buffer)));
        if (deviceResult < 0) {
            *error = buffer[0] ? QString::fromLocal8Bit(buffer)
                               : jlinkError(deviceResult);
            return false;
        }
    }
    return true;
}

bool JLinkApi::Private::run(const QString &function, int result,
                            QString *error)
{
    if (result >= 0)
        return true;
    *error = QStringLiteral("%1失败：%2").arg(function, jlinkError(result));
    return false;
}

JLinkApi::JLinkApi() : pimpl(new Private) {}

JLinkApi::~JLinkApi()
{
    close();
    delete pimpl;
}

bool JLinkApi::load(const QString &dllPath, QString *error)
{
    close();
    pimpl->library.reset();

    const QFileInfo file(dllPath);
    if (!file.isFile()) {
        if (error) *error = QStringLiteral("未找到 J-Link DLL");
        return false;
    }

    auto library = std::make_unique<QLibrary>(dllPath);
    if (!library->load()) {
        if (error) *error = library->errorString();
        return false;
    }
    QString resolveError;
    if (!pimpl->resolve(library.get(), &resolveError)) {
        if (error) *error = resolveError;
        library->unload();
        return false;
    }
    pimpl->library = std::move(library);
    return true;
}

bool JLinkApi::open(QString *error)
{
    if (!pimpl->library) {
        if (error) *error = QStringLiteral("J-Link DLL 尚未加载");
        return false;
    }
    const char *openError = pimpl->open();
    if (openError) {
        if (error) *error = QString::fromLocal8Bit(openError);
        return false;
    }
    pimpl->opened = true;
    return true;
}

void JLinkApi::close()
{
    pimpl->rttRunning = false;
    if (pimpl->opened && pimpl->close)
        pimpl->close();
    pimpl->opened = false;
}

bool JLinkApi::isLoaded() const
{
    return pimpl->library && pimpl->library->isLoaded();
}

bool JLinkApi::probe(const JLinkConfig &config, JLinkProbeInfo *info,
                     QString *error)
{
    QString localError;
    if (!load(config.dllPath, &localError) || !open(&localError)
        || !pimpl->configure(config, &localError)) {
        if (error) *error = localError;
        close();
        return false;
    }

    if (!config.device.trimmed().isEmpty()) {
        const int result = pimpl->connect();
        if (!pimpl->run(QStringLiteral("连接目标芯片"), result, &localError)) {
            if (error) *error = localError;
            close();
            return false;
        }
    }

    if (info) {
        info->targetDevice = config.device.trimmed();
        info->serialNumber = QString::number(pimpl->getSerialNumber());
        info->hardwareVersion =
            formatHardwareVersion(pimpl->getHardwareVersion());
        if (pimpl->isConnected() > 0) {
            info->idcode = pimpl->getIdCode();
            const int family = pimpl->getDeviceFamily();
            if (family > 0)
                info->coreName = QStringLiteral("Device family %1").arg(family);
        }
    }
    close();
    return true;
}

bool JLinkApi::flash(const JLinkConfig &config, const QString &hexPath,
                     QString *error)
{
    if (config.device.trimmed().isEmpty()) {
        if (error) *error = QStringLiteral("烧录前必须选择目标芯片型号");
        return false;
    }

    QString localError;
    if (!load(config.dllPath, &localError) || !open(&localError)
        || !pimpl->configure(config, &localError)) {
        if (error) *error = localError;
        close();
        return false;
    }
    if (!pimpl->run(QStringLiteral("连接目标芯片"), pimpl->connect(),
                    &localError)) {
        if (error) *error = localError;
        close();
        return false;
    }

    const QByteArray nativePath =
        QFileInfo(hexPath).absoluteFilePath().toLocal8Bit();
    const int downloadResult = pimpl->downloadFile(nativePath.constData(), 0);
    if (!pimpl->run(QStringLiteral("下载 HEX"), downloadResult, &localError)) {
        if (error) *error = localError;
        close();
        return false;
    }

    pimpl->reset();
    pimpl->go();
    close();
    return true;
}

bool JLinkApi::startRtt(const JLinkConfig &config, QString *error)
{
    if (config.device.trimmed().isEmpty()) {
        if (error)
            *error = QStringLiteral("RTT 需要目标芯片型号");
        return false;
    }

    QString localError;
    if (!load(config.dllPath, &localError) || !open(&localError)
        || !pimpl->configure(config, &localError)) {
        if (error)
            *error = localError;
        close();
        return false;
    }
    if (!pimpl->run(QStringLiteral("连接目标芯片"), pimpl->connect(),
                    &localError)) {
        if (error)
            *error = localError;
        close();
        return false;
    }
    if (!supportsRtt()) {
        if (error)
            *error = QStringLiteral("当前 J-Link DLL 不支持 RTT");
        close();
        return false;
    }

    const int result = pimpl->rttControl(RttCmdStart, nullptr);
    if (!pimpl->run(QStringLiteral("启动 RTT"), result, &localError)) {
        if (error)
            *error = localError;
        close();
        return false;
    }
    pimpl->rttRunning = true;
    return true;
}

void JLinkApi::stopRtt()
{
    if (pimpl->rttRunning && pimpl->rttControl)
        pimpl->rttControl(RttCmdStop, nullptr);
    pimpl->rttRunning = false;
    close();
}

int JLinkApi::readRtt(int bufferIndex, char *buffer, int maxBytes,
                      QString *error)
{
    if (!pimpl->rttRunning || !pimpl->rttRead || !buffer || maxBytes <= 0)
        return -1;

    const int count =
        pimpl->rttRead(bufferIndex, buffer, maxBytes);
    if (count < 0) {
        if (error)
            *error = jlinkError(count);
        return -1;
    }
    return qMin(count, maxBytes);
}

bool JLinkApi::writeRtt(int bufferIndex, const QByteArray &data,
                        QString *error)
{
    if (!pimpl->rttRunning || !pimpl->rttWrite || data.isEmpty()) {
        if (error)
            *error = QStringLiteral("RTT 尚未启动");
        return false;
    }

    const int count = pimpl->rttWrite(
        bufferIndex, data.constData(), data.size());
    if (count < 0) {
        if (error)
            *error = jlinkError(count);
        return false;
    }
    if (count != data.size()) {
        if (error)
            *error = QStringLiteral("RTT 写入不完整（%1/%2 字节）")
                         .arg(count).arg(data.size());
        return false;
    }
    return count == data.size();
}

bool JLinkApi::supportsRtt() const
{
    return pimpl->rttControl && pimpl->rttRead && pimpl->rttWrite;
}
