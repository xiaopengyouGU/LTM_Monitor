#include "camera_widget.h"

#include "camera.h"
#include "ui_camera_widget.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QHideEvent>
#include <QImageReader>
#include <QImageWriter>
#include <QMessageBox>
#include <QPixmap>
#include <QStandardPaths>
#include <QShowEvent>
#include <QWheelEvent>

class CameraWidget::Private
{
public:
    explicit Private(CameraWidget *q) : q(q) {}
    ~Private() { delete ui; }

    void setup();
    void setStatus(const QString &text, const QString &color);
    void showImage(const QImage &image);
    void refreshImage();
    void setZoom(double zoom);
    bool startStream();

    CameraWidget  *q = nullptr;
    Ui::CameraWidget *ui = nullptr;
    CameraManager *m_manager = nullptr;
    QImage         m_image;
    QElapsedTimer  m_infoThrottle;
    double         m_zoom = 1.0;
    QString        m_statusText;
    QString        m_statusColor;
    bool           m_hasFrameInfo = false;
    bool           m_connected = false;
    bool           m_connecting = false;
    bool           m_autoReconnect = false;
    bool           m_suspended = false;
};

void CameraWidget::Private::setup()
{
    QFont font = q->font();
    font.setPointSize(11);
    q->setFont(font);

    ui = new Ui::CameraWidget;
    ui->setupUi(q);
    setStatus(QStringLiteral("未连接"), QStringLiteral("#777777"));
    m_infoThrottle.start();

    ui->labCameraImage->installEventFilter(q);
    QObject::connect(ui->btnCameraConnect, &QPushButton::clicked,
                     q, [this]() { q->onConnectButtonClicked(); });
    QObject::connect(ui->btnCameraImport, &QPushButton::clicked,
                     q, [this]() { q->onImportButtonClicked(); });
    QObject::connect(ui->btnCameraSave, &QPushButton::clicked,
                     q, [this]() { q->onSaveButtonClicked(); });
}

void CameraWidget::Private::setStatus(const QString &text,
                                      const QString &color)
{
    if (text == m_statusText && color == m_statusColor)
        return;
    m_statusText = text;
    m_statusColor = color;
    ui->labCameraStatus->setText(text);
    ui->labCameraStatus->setStyleSheet(
        QStringLiteral("color:%1;").arg(color));
}

void CameraWidget::Private::refreshImage()
{
    if (m_image.isNull()) {
        ui->labCameraImage->setPixmap(QPixmap());
        ui->labCameraImage->setText(
            QStringLiteral("等待 MaixCAM JPEG 图像"));
        return;
    }

    const QSize viewportSize = ui->labCameraImage->size();
    const QSize fitSize =
        m_image.size().scaled(viewportSize, Qt::KeepAspectRatio);
    QSize targetSize(
        qMax(1, qRound(fitSize.width() * m_zoom)),
        qMax(1, qRound(fitSize.height() * m_zoom)));
    const QPixmap pixmap = QPixmap::fromImage(m_image).scaled(
        targetSize, Qt::KeepAspectRatio, Qt::FastTransformation);
    ui->labCameraImage->setText(QString());
    ui->labCameraImage->setPixmap(pixmap);
}

void CameraWidget::Private::setZoom(double zoom)
{
    m_zoom = qBound(0.25, zoom, 4.0);
    refreshImage();
}

void CameraWidget::Private::showImage(const QImage &image)
{
    m_image = image;
    ui->btnCameraSave->setEnabled(!m_image.isNull());
    refreshImage();
}

CameraWidget::CameraWidget(QWidget *parent)
    : QWidget(parent), pimpl(new Private(this))
{
    pimpl->setup();
    setAttribute(Qt::WA_DeleteOnClose, false);
}

CameraWidget::~CameraWidget()
{
    delete pimpl;
}

void CameraWidget::connectManager(CameraManager *manager)
{
    if (!manager || pimpl->m_manager == manager)
        return;

    if (pimpl->m_manager)
        disconnect(pimpl->m_manager, nullptr, this, nullptr);
    pimpl->m_manager = manager;
    connect(manager, &CameraManager::cameraFrameReady,
            this, &CameraWidget::onCameraFrameReady);
    connect(manager, &CameraManager::cameraOpened,
            this, &CameraWidget::onCameraOpened);
    connect(manager, &CameraManager::cameraClosed,
            this, &CameraWidget::onCameraClosed);
    connect(manager, &CameraManager::cameraError,
            this, &CameraWidget::onCameraError);
    connect(manager, &CameraManager::cameraOnlineChanged,
            this, &CameraWidget::onCameraOnlineChanged);
}

void CameraWidget::onConnectButtonClicked()
{
    if (!pimpl->m_manager || pimpl->m_connecting)
        return;

    if (pimpl->m_connected) {
        pimpl->m_autoReconnect = false;
        pimpl->m_manager->close();
        return;
    }

    pimpl->startStream();
}

bool CameraWidget::Private::startStream()
{
    if (!m_manager)
        return false;

    CameraConfig config;
    config.url = ui->editCameraUrl->text().trimmed();
    m_autoReconnect = true;
    m_connecting = true;
    ui->btnCameraConnect->setEnabled(false);
    ui->btnCameraConnect->setText(QStringLiteral("连接中..."));
    setStatus(QStringLiteral("连接中..."), QStringLiteral("#1565c0"));
    m_manager->open(config);
    return true;
}

void CameraWidget::onCameraFrameReady(const QImage &image, quint32 frameId,
                                      quint64 timestampMs, int jpegSize)
{
    pimpl->showImage(image);
    pimpl->setStatus(QStringLiteral("接收中"), QStringLiteral("#2e7d32"));
    if (!pimpl->m_hasFrameInfo || pimpl->m_infoThrottle.elapsed() >= 500) {
        pimpl->m_hasFrameInfo = true;
        pimpl->m_infoThrottle.restart();
        pimpl->ui->labCameraFrameInfo->setText(
            QStringLiteral("帧号 %1 | %2x%3 | %4 KB | 设备时间 %5 ms")
                .arg(frameId)
                .arg(image.width())
                .arg(image.height())
                .arg(jpegSize / 1024.0, 0, 'f', 1)
                .arg(timestampMs));
    }
}

bool CameraWidget::loadImageFile(const QString &filePath, QString *error)
{
    QImageReader reader(filePath);
    reader.setAutoTransform(true);
    const QImage image = reader.read();
    if (image.isNull()) {
        if (error)
            *error = reader.errorString();
        return false;
    }

    pimpl->showImage(image);
    pimpl->setStatus(QStringLiteral("本地图片"), QStringLiteral("#1565c0"));
    pimpl->ui->labCameraFrameInfo->setText(
        QStringLiteral("本地图片 | %1 | %2x%3")
            .arg(QFileInfo(filePath).fileName())
            .arg(image.width())
            .arg(image.height()));
    return true;
}

bool CameraWidget::saveImageFile(const QString &filePath, QString *error) const
{
    if (pimpl->m_image.isNull()) {
        if (error)
            *error = QStringLiteral("当前没有可保存的图像");
        return false;
    }

    QImageWriter writer(filePath);
    const QString suffix = QFileInfo(filePath).suffix().toLower();
    if (suffix == QStringLiteral("jpg") || suffix == QStringLiteral("jpeg"))
        writer.setQuality(95);
    if (!writer.write(pimpl->m_image)) {
        if (error)
            *error = writer.errorString();
        return false;
    }
    return true;
}

bool CameraWidget::hasImage() const
{
    return !pimpl->m_image.isNull();
}

void CameraWidget::onImportButtonClicked()
{
    QString initialPath =
        QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (initialPath.isEmpty())
        initialPath = QDir::homePath();

    const QString filePath = QFileDialog::getOpenFileName(
        this, QStringLiteral("导入图片"), initialPath,
        QStringLiteral("图像文件 (*.jpg *.jpeg *.png *.bmp);;所有文件 (*.*)"));
    if (filePath.isEmpty())
        return;

    QString error;
    if (!loadImageFile(filePath, &error)) {
        QMessageBox::warning(
            this, QStringLiteral("导入失败"),
            QStringLiteral("无法读取图片：\n%1").arg(error));
    }
}

void CameraWidget::onSaveButtonClicked()
{
    QString initialPath =
        QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (initialPath.isEmpty())
        initialPath = QDir::homePath();
    const QString defaultName =
        QStringLiteral("maixcam_%1.jpg")
            .arg(QDateTime::currentDateTime().toString(
                QStringLiteral("yyyyMMdd_HHmmss")));
    initialPath = QDir(initialPath).filePath(defaultName);

    QFileDialog dialog(
        this, QStringLiteral("保存图片"), initialPath,
        QStringLiteral("JPEG (*.jpg *.jpeg);;PNG (*.png);;BMP (*.bmp)"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setFileMode(QFileDialog::AnyFile);
    dialog.selectFile(initialPath);
    if (dialog.exec() != QDialog::Accepted)
        return;

    QString filePath = dialog.selectedFiles().value(0);
    if (filePath.isEmpty())
        return;
    if (QFileInfo(filePath).suffix().isEmpty()) {
        QString suffix = QStringLiteral("jpg");
        if (dialog.selectedNameFilter().startsWith(QStringLiteral("PNG")))
            suffix = QStringLiteral("png");
        else if (dialog.selectedNameFilter().startsWith(QStringLiteral("BMP")))
            suffix = QStringLiteral("bmp");
        filePath += QLatin1Char('.') + suffix;
    }

    QString error;
    if (!saveImageFile(filePath, &error)) {
        QMessageBox::warning(
            this, QStringLiteral("保存失败"),
            QStringLiteral("无法保存图片：\n%1").arg(error));
        return;
    }
    pimpl->ui->labCameraFrameInfo->setText(
        QStringLiteral("图片已保存：%1").arg(QDir::toNativeSeparators(filePath)));
}

void CameraWidget::onCameraOpened(bool success, const QString &msg)
{
    pimpl->m_connecting = false;
    pimpl->ui->btnCameraConnect->setEnabled(true);
    if (!success) {
        pimpl->m_connected = false;
        pimpl->ui->btnCameraConnect->setText(QStringLiteral("连接"));
        pimpl->ui->editCameraUrl->setEnabled(true);
        pimpl->setStatus(msg, QStringLiteral("#d32f2f"));
        return;
    }

    pimpl->m_connected = true;
    pimpl->ui->btnCameraConnect->setText(QStringLiteral("断开"));
    pimpl->ui->editCameraUrl->setEnabled(false);
    pimpl->ui->labCameraFrameInfo->setText(QStringLiteral("等待第一帧图像"));
    pimpl->m_hasFrameInfo = false;
    pimpl->setStatus(QStringLiteral("已连接"), QStringLiteral("#2e7d32"));
}

void CameraWidget::onCameraClosed()
{
    pimpl->m_connected = false;
    pimpl->m_connecting = false;
    pimpl->ui->btnCameraConnect->setEnabled(true);
    pimpl->ui->btnCameraConnect->setText(QStringLiteral("连接"));
    pimpl->ui->editCameraUrl->setEnabled(true);
    pimpl->setStatus(QStringLiteral("已断开"), QStringLiteral("#777777"));
}

void CameraWidget::onCameraError(const QString &msg)
{
    pimpl->setStatus(msg, QStringLiteral("#d32f2f"));
}

void CameraWidget::onCameraOnlineChanged(bool online)
{
    if (online)
        pimpl->setStatus(QStringLiteral("已连接"), QStringLiteral("#2e7d32"));
}

bool CameraWidget::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == pimpl->ui->labCameraImage) {
        if (event->type() == QEvent::Resize) {
            pimpl->refreshImage();
        } else if (event->type() == QEvent::Wheel) {
            auto *wheel = static_cast<QWheelEvent *>(event);
            pimpl->setZoom(pimpl->m_zoom
                           * (wheel->angleDelta().y() > 0 ? 1.25 : 0.8));
            return true;
        } else if (event->type() == QEvent::MouseButtonDblClick) {
            pimpl->setZoom(1.0);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void CameraWidget::hideEvent(QHideEvent *event)
{
    if (pimpl->m_manager
        && (pimpl->m_connected || pimpl->m_connecting)
        && pimpl->m_autoReconnect) {
        pimpl->m_suspended = true;
        pimpl->m_manager->close();
    }
    QWidget::hideEvent(event);
}

void CameraWidget::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (pimpl->m_suspended && pimpl->m_autoReconnect) {
        pimpl->m_suspended = false;
        pimpl->startStream();
    }
}
