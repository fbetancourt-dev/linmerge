#pragma once

#include <QImage>
#include <QLabel>
#include <QScrollArea>
#include <QWidget>

namespace winmerge {

class ImageDiffWidget : public QWidget {
    Q_OBJECT
public:
    explicit ImageDiffWidget(QWidget* parent = nullptr);

    bool loadImages(const QString& leftPath, const QString& rightPath);
    static bool isImageFile(const QString& path);

signals:
    void statusChanged(const QString& summary);

private:
    void updateViews();

    QImage m_imgLeft;
    QImage m_imgRight;
    QImage m_imgDiff;
    double m_zoom = 1.0;
    bool m_syncing = false;
    int m_diffPixels = 0;

    QLabel* m_lblLeftInfo = nullptr;
    QLabel* m_lblDiffInfo = nullptr;
    QLabel* m_lblRightInfo = nullptr;
    QLabel* m_viewLeft = nullptr;
    QLabel* m_viewDiff = nullptr;
    QLabel* m_viewRight = nullptr;
    QScrollArea* m_scrollLeft = nullptr;
    QScrollArea* m_scrollDiff = nullptr;
    QScrollArea* m_scrollRight = nullptr;
};

}  // namespace winmerge
