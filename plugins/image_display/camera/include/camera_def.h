#ifndef CAMERA_DEF_H
#define CAMERA_DEF_H

#include <QMetaType>
#include <QString>
#include <QtGlobal>

struct CameraConfig
{
    QString url;
};

Q_DECLARE_METATYPE(CameraConfig)

#endif // CAMERA_DEF_H
