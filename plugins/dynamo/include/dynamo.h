#ifndef DYNAMO_H
#define DYNAMO_H

#include <QByteArray>
#include <QList>
#include <QMetaType>
#include <QObject>
#include <QString>

#if defined(DYNAMO_CORE_STATIC)
#  define DYNAMO_EXPORT
#elif defined(DYNAMO_CORE_LIBRARY)
#  define DYNAMO_EXPORT Q_DECL_EXPORT
#else
#  define DYNAMO_EXPORT Q_DECL_IMPORT
#endif

struct DynamoConfig
{
    QString torquePort;
    QString encoderPort;
};

enum DynamoValueIndex
{
    DynamoValue_Torque = 0,
    DynamoValue_Speed,
    DynamoValue_Power,
    DynamoValue_Position,
    DynamoValue_Count
};

class DYNAMO_EXPORT DynamoManager : public QObject
{
    Q_OBJECT
public:
    explicit DynamoManager(QObject *parent = nullptr);
    ~DynamoManager() override;

    void start();
    void stop();
    void open(const DynamoConfig &config);
    void close();
    void startTorqueTest(int targetTorque, int pidStartSpeed,
                         int pidEndSpeed);
    void startStallTest(int currentMa);
    void stopOutput();

signals:
    void openFinished(bool success, const QString &message);
    void closed();
    void errorOccurred(const QString &message);
    void valuesChanged(const QList<double> &values);
    void controlFinished(bool success, const QString &message);
    void refreshPortsRequested();

private:
    Q_DISABLE_COPY(DynamoManager)
    class Private;
    Private *pimpl = nullptr;
};

Q_DECLARE_METATYPE(DynamoConfig)

#endif // DYNAMO_H
