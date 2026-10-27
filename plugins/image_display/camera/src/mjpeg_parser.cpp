#include "mjpeg_parser.h"

#include <QRegularExpression>

namespace {
constexpr int kMaxJpegSize = 8 * 1024 * 1024;
constexpr int kMaxHeaderSize = 64 * 1024;

int contentLength(const QByteArray &headers)
{
    const QRegularExpression re(
        QStringLiteral("content-length\\s*:\\s*(\\d+)"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = re.match(QString::fromLatin1(headers));
    return match.hasMatch() ? match.captured(1).toInt() : -1;
}
}

void MjpegParser::clear()
{
    m_buffer.clear();
    m_boundary.clear();
}

bool MjpegParser::setBoundary(const QString &boundary, QString *error)
{
    QString value = boundary.trimmed();
    if (value.startsWith(QLatin1Char('"')) && value.endsWith(QLatin1Char('"')))
        value = value.mid(1, value.size() - 2);
    if (!value.startsWith(QStringLiteral("--")))
        value.prepend(QStringLiteral("--"));
    if (value.size() <= 2) {
        if (error)
            *error = QStringLiteral("MJPEG boundary 为空");
        return false;
    }
    m_boundary = value.toLatin1();
    return true;
}

QString MjpegParser::boundaryFromContentType(
    const QString &contentType, QString *error)
{
    const QRegularExpression re(
        QStringLiteral("boundary\\s*=\\s*(?:\"([^\"]+)\"|([^;\\s]+))"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = re.match(contentType);
    QString boundary = match.captured(1);
    if (boundary.isEmpty())
        boundary = match.captured(2);
    if (boundary.isEmpty() && error)
        *error = QStringLiteral("MJPEG 响应缺少 boundary");
    return boundary;
}

void MjpegParser::append(const QByteArray &bytes)
{
    if (!bytes.isEmpty())
        m_buffer.append(bytes);
}

MjpegParser::Result MjpegParser::takeFrame(QByteArray &jpeg, QString *error)
{
    jpeg.clear();
    if (m_boundary.isEmpty()) {
        if (error)
            *error = QStringLiteral("MJPEG boundary 未设置");
        return Error;
    }

    const int marker = m_buffer.indexOf(m_boundary);
    if (marker < 0) {
        const int keep = m_boundary.size() + 4;
        if (m_buffer.size() > keep)
            m_buffer.remove(0, m_buffer.size() - keep);
        return NeedMoreData;
    }
    if (marker > 0)
        m_buffer.remove(0, marker);

    const int afterMarker = m_boundary.size();
    if (m_buffer.size() < afterMarker + 2)
        return NeedMoreData;
    if (m_buffer.mid(afterMarker, 2) == QByteArrayLiteral("--")) {
        if (error)
            *error = QStringLiteral("MJPEG 图像流已结束");
        return Error;
    }

    const int delimiterEnd = m_buffer.indexOf(
        QByteArrayLiteral("\r\n"), afterMarker);
    if (delimiterEnd < 0)
        return NeedMoreData;
    const int partHeaderEnd = m_buffer.indexOf(
        QByteArrayLiteral("\r\n\r\n"), delimiterEnd + 2);
    if (partHeaderEnd < 0) {
        if (m_buffer.size() > kMaxHeaderSize) {
            if (error)
                *error = QStringLiteral("MJPEG 分段头过长");
            return Error;
        }
        return NeedMoreData;
    }

    const QByteArray partHeaders =
        m_buffer.mid(delimiterEnd + 2, partHeaderEnd - delimiterEnd - 2);
    const int bodyStart = partHeaderEnd + 4;
    const int length = contentLength(partHeaders);
    if (length > kMaxJpegSize) {
        if (error)
            *error = QStringLiteral("MJPEG 单帧超过 8 MiB");
        return Error;
    }

    int bodyEnd = -1;
    int consume = -1;
    if (length >= 0) {
        if (m_buffer.size() < bodyStart + length)
            return NeedMoreData;
        bodyEnd = bodyStart + length;
        consume = bodyEnd;
    } else {
        const QByteArray nextMarker = QByteArrayLiteral("\r\n") + m_boundary;
        bodyEnd = m_buffer.indexOf(nextMarker, bodyStart);
        if (bodyEnd < 0)
            return NeedMoreData;
        consume = bodyEnd + 2;
    }

    jpeg = m_buffer.mid(bodyStart, bodyEnd - bodyStart);
    m_buffer.remove(0, consume);
    if (m_buffer.startsWith(QByteArrayLiteral("\r\n")))
        m_buffer.remove(0, 2);

    if (jpeg.isEmpty()) {
        if (error)
            *error = QStringLiteral("MJPEG 包含空 JPEG 分段");
        return Error;
    }
    return FrameReady;
}
