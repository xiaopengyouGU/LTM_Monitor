#ifndef FAT_FISH_WIDGET_H
#define FAT_FISH_WIDGET_H

#include <QPoint>
#include <QPixmap>
#include <QWidget>

class FatFishWidget final : public QWidget
{
public:
    explicit FatFishWidget(QWidget *parent = nullptr);

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    QRect imageTarget() const;
    void updateWindowMask();

    QPixmap m_image;
    QPoint m_dragOffset;
    bool m_dragging = false;
};

#endif // FAT_FISH_WIDGET_H
