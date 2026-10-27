#ifndef MJPEG_PARSER_H
#define MJPEG_PARSER_H

#include <QByteArray>
#include <QString>

class MjpegParser
{
public:
    enum Result {
        NeedMoreData,
        FrameReady,
        Error
    };

    void clear();
    bool setBoundary(const QString &boundary, QString *error = nullptr);
    void append(const QByteArray &bytes);
    Result takeFrame(QByteArray &jpeg, QString *error = nullptr);

    static QString boundaryFromContentType(
        const QString &contentType, QString *error = nullptr);

private:
    QByteArray m_buffer;
    QByteArray m_boundary;
};

#endif // MJPEG_PARSER_H
