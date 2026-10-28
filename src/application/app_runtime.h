#ifndef APP_RUNTIME_H
#define APP_RUNTIME_H

#include <QObject>

class MainWindow;

// 应用组合根：创建并连接所有具体实现，MainWindow 只接收其接口。
class AppRuntime : public QObject
{
    Q_OBJECT
public:
    explicit AppRuntime(QObject *parent = nullptr);
    ~AppRuntime() override;

    bool start();
    void stop();
    MainWindow *mainWindow() const;

private:
    Q_DISABLE_COPY(AppRuntime)
    class Private;
    Private *pimpl = nullptr;
};

#endif // APP_RUNTIME_H
