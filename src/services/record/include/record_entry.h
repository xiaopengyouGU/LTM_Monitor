#ifndef RECORD_ENTRY_H
#define RECORD_ENTRY_H

#include <QMetaType>
#include <QString>

struct RecordEntry
{
    qint64 id = 0;
    int priority = 0;
    qint64 timestamp = 0;
    QString content;
};

Q_DECLARE_METATYPE(RecordEntry)
Q_DECLARE_METATYPE(QList<RecordEntry>)

#endif // RECORD_ENTRY_H
