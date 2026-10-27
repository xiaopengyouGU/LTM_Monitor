#ifndef CAMERA_WIDGET_H
#define CAMERA_WIDGET_H

#include <QImage>
#include <QWidget>

#if defined(CAMERA_WIDGET_STATIC)
#  define CAMERA_WIDGET_EXPORT
#elif defined(CAMERA_WIDGET_LIBRARY)
#  define CAMERA_WIDGET_EXPORT Q_DECL_EXPORT
#else
#  define CAMERA_WIDGET_EXPORT Q_DECL_IMPORT
#endif

class CameraManager;
class QEvent;
class QHideEvent;
class QShowEvent;

class CAMERA_WIDGET_EXPORT CameraWidget : public QWidget
{
    Q_OBJECT
public:
    explicit CameraWidget(QWidget *parent = nullptr);
    ~CameraWidget();

    void connectManager(CameraManager *manager);
    bool loadImageFile(const QString &filePath, QString *error = nullptr);
    bool saveImageFile(const QString &filePath, QString *error = nullptr) const;
    bool hasImage() const;

public slots:
    void onCameraFrameReady(const QImage &image, quint32 frameId,
                            quint64 timestampMs, int jpegSize);
    void onCameraOpened(bool success, const QString &msg);
    void onCameraClosed();
    void onCameraError(const QString &msg);
    void onCameraOnlineChanged(bool online);

private slots:
    void onConnectButtonClicked();
    void onImportButtonClicked();
    void onSaveButtonClicked();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    Q_DISABLE_COPY(CameraWidget)
    class Private;
    Private *pimpl = nullptr;
};

#endif // CAMERA_WIDGET_H
