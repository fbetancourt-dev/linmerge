#include "ImageDiffWidget.hpp"

#include <QComboBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QPixmap>
#include <QScrollBar>
#include <QSplitter>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace winmerge {

bool ImageDiffWidget::isImageFile(const QString& path) {
    static const QStringList exts = {"png", "jpg", "jpeg", "bmp", "gif", "webp", "ico", "tif", "tiff"};
    return exts.contains(QFileInfo(path).suffix().toLower());
}

ImageDiffWidget::ImageDiffWidget(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);
    root->setSpacing(4);

    auto* bar = new QHBoxLayout();
    bar->addWidget(new QLabel("Zoom:", this));
    auto* cmbZoom = new QComboBox(this);
    cmbZoom->addItems({"25%", "50%", "100%", "150%", "200%", "400%"});
    cmbZoom->setCurrentText("100%");
    connect(cmbZoom, &QComboBox::currentTextChanged, this, [this](const QString& txt) {
        QString num = txt;
        num.remove('%');
        m_zoom = std::clamp(num.toDouble() / 100.0, 0.25, 4.0);
        updateViews();
    });
    bar->addWidget(cmbZoom);
    bar->addStretch(1);
    root->addLayout(bar);

    auto* splitter = new QSplitter(Qt::Horizontal, this);

    auto makePane = [this](const QString& title, QLabel*& infoOut, QLabel*& viewOut, QScrollArea*& scrollOut) {
        auto* box = new QWidget(this);
        auto* v = new QVBoxLayout(box);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(2);
        infoOut = new QLabel(title, box);
        infoOut->setStyleSheet("font-weight: bold; padding: 2px 4px;");
        scrollOut = new QScrollArea(box);
        scrollOut->setWidgetResizable(false);
        scrollOut->setAlignment(Qt::AlignCenter);
        viewOut = new QLabel(scrollOut);
        viewOut->setAlignment(Qt::AlignCenter);
        scrollOut->setWidget(viewOut);
        v->addWidget(infoOut);
        v->addWidget(scrollOut, 1);
        return box;
    };

    splitter->addWidget(makePane("Left", m_lblLeftInfo, m_viewLeft, m_scrollLeft));
    splitter->addWidget(makePane("Pixel Diff", m_lblDiffInfo, m_viewDiff, m_scrollDiff));
    splitter->addWidget(makePane("Right", m_lblRightInfo, m_viewRight, m_scrollRight));
    root->addWidget(splitter, 1);

    auto syncScroll = [this](QScrollArea* src, QScrollArea* d1, QScrollArea* d2) {
        connect(src->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this, d1, d2](int val) {
            if (m_syncing) return;
            m_syncing = true;
            d1->horizontalScrollBar()->setValue(val);
            d2->horizontalScrollBar()->setValue(val);
            m_syncing = false;
        });
        connect(src->verticalScrollBar(), &QScrollBar::valueChanged, this, [this, d1, d2](int val) {
            if (m_syncing) return;
            m_syncing = true;
            d1->verticalScrollBar()->setValue(val);
            d2->verticalScrollBar()->setValue(val);
            m_syncing = false;
        });
    };
    syncScroll(m_scrollLeft, m_scrollDiff, m_scrollRight);
    syncScroll(m_scrollDiff, m_scrollLeft, m_scrollRight);
    syncScroll(m_scrollRight, m_scrollLeft, m_scrollDiff);
}

bool ImageDiffWidget::loadImages(const QString& leftPath, const QString& rightPath) {
    bool okL = m_imgLeft.load(leftPath);
    bool okR = m_imgRight.load(rightPath);
    if (okL) m_imgLeft = m_imgLeft.convertToFormat(QImage::Format_ARGB32);
    if (okR) m_imgRight = m_imgRight.convertToFormat(QImage::Format_ARGB32);

    const int w = std::max(m_imgLeft.width(), m_imgRight.width());
    const int h = std::max(m_imgLeft.height(), m_imgRight.height());
    m_diffPixels = 0;

    if (w > 0 && h > 0) {
        m_imgDiff = QImage(w, h, QImage::Format_ARGB32);
        for (int y = 0; y < h; ++y) {
            const QRgb* rowL = (y < m_imgLeft.height()) ? reinterpret_cast<const QRgb*>(m_imgLeft.constScanLine(y)) : nullptr;
            const QRgb* rowR = (y < m_imgRight.height()) ? reinterpret_cast<const QRgb*>(m_imgRight.constScanLine(y)) : nullptr;
            QRgb* rowD = reinterpret_cast<QRgb*>(m_imgDiff.scanLine(y));
            for (int x = 0; x < w; ++x) {
                const bool inL = (rowL && x < m_imgLeft.width());
                const bool inR = (rowR && x < m_imgRight.width());
                if (inL && inR) {
                    const QRgb pL = rowL[x];
                    const QRgb pR = rowR[x];
                    if (pL == pR) {
                        const int gray = (qRed(pL) * 30 + qGreen(pL) * 59 + qBlue(pL) * 11) / 250;
                        rowD[x] = qRgba(gray, gray, gray, 255);
                    } else {
                        ++m_diffPixels;
                        const int delta = std::max({std::abs(qRed(pL) - qRed(pR)),
                                                    std::abs(qGreen(pL) - qGreen(pR)),
                                                    std::abs(qBlue(pL) - qBlue(pR))});
                        const int intensity = std::clamp(120 + delta / 2, 140, 255);
                        rowD[x] = qRgba(intensity, 30, 120, 255);
                    }
                } else {
                    ++m_diffPixels;
                    rowD[x] = qRgba(255, 80, 80, 255);
                }
            }
        }
    }

    m_lblLeftInfo->setText(okL ? QString("Left: %1 (%2x%3)").arg(QFileInfo(leftPath).fileName()).arg(m_imgLeft.width()).arg(m_imgLeft.height())
                               : QString("Left: (failed to load)"));
    m_lblRightInfo->setText(okR ? QString("Right: %1 (%2x%3)").arg(QFileInfo(rightPath).fileName()).arg(m_imgRight.width()).arg(m_imgRight.height())
                                : QString("Right: (failed to load)"));
    const double pct = (w > 0 && h > 0) ? (100.0 * m_diffPixels / (static_cast<double>(w) * h)) : 0.0;
    m_lblDiffInfo->setText(QString("Pixel Diff: %1 px (%2%)").arg(m_diffPixels).arg(pct, 0, 'f', 2));
    emit statusChanged(QString("Image Compare: %1 differing pixels (%2%)").arg(m_diffPixels).arg(pct, 0, 'f', 2));

    updateViews();
    return okL && okR;
}

void ImageDiffWidget::updateViews() {
    auto applyImg = [this](QLabel* lbl, const QImage& img) {
        if (img.isNull()) {
            lbl->clear();
            lbl->resize(0, 0);
            return;
        }
        const QSize target(std::max(1, qRound(img.width() * m_zoom)),
                           std::max(1, qRound(img.height() * m_zoom)));
        QPixmap pm = QPixmap::fromImage(img.scaled(target, Qt::IgnoreAspectRatio,
                                                   m_zoom >= 2.0 ? Qt::FastTransformation : Qt::SmoothTransformation));
        lbl->setPixmap(pm);
        lbl->resize(pm.size());
    };
    applyImg(m_viewLeft, m_imgLeft);
    applyImg(m_viewDiff, m_imgDiff);
    applyImg(m_viewRight, m_imgRight);
}

}  // namespace winmerge
