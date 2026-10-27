#include "mjpeg_parser.h"

namespace {

QByteArray withLength(const QByteArray &jpeg)
{
    return QByteArrayLiteral("--test-boundary\r\n")
        + QByteArrayLiteral("Content-Type: image/jpeg\r\nContent-Length: ")
        + QByteArray::number(jpeg.size()) + QByteArrayLiteral("\r\n\r\n")
        + jpeg + QByteArrayLiteral("\r\n");
}

QByteArray withoutLength(const QByteArray &jpeg)
{
    return QByteArrayLiteral("--test-boundary\r\n")
        + QByteArrayLiteral("Content-Type: image/jpeg\r\n\r\n")
        + jpeg + QByteArrayLiteral("\r\n");
}

}

int main()
{
    QString error;
    if (MjpegParser::boundaryFromContentType(
            QStringLiteral("multipart/x-mixed-replace; boundary=\"abc\""),
            &error) != QStringLiteral("abc")) {
        return 1;
    }

    MjpegParser parser;
    if (!parser.setBoundary(QStringLiteral("test-boundary"), &error))
        return 2;

    const QByteArray first = "first-jpeg";
    const QByteArray second = "second-jpeg";
    const QByteArray stream =
        withoutLength(first) + withLength(second);
    parser.append(stream.left(31));

    QByteArray frame;
    if (parser.takeFrame(frame, &error) != MjpegParser::NeedMoreData)
        return 3;

    parser.append(stream.mid(31));
    if (parser.takeFrame(frame, &error) != MjpegParser::FrameReady
        || frame != first) {
        return 4;
    }
    if (parser.takeFrame(frame, &error) != MjpegParser::FrameReady
        || frame != second) {
        return 5;
    }
    if (parser.takeFrame(frame, &error) != MjpegParser::NeedMoreData)
        return 6;

    parser.append(QByteArrayLiteral("--test-boundary--\r\n"));
    if (parser.takeFrame(frame, &error) != MjpegParser::Error)
        return 7;

    return 0;
}
