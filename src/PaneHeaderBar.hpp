#pragma once

#include "ColorScheme.hpp"

#include <QLineEdit>
#include <QToolButton>
#include <QWidget>

namespace winmerge {

class PaneHeaderBar : public QWidget {
    Q_OBJECT
public:
    explicit PaneHeaderBar(const QString& defaultLabel, QWidget* parent = nullptr);

    void setFilePath(const QString& path);
    void setCaption(const QString& caption);
    void setActive(bool active);
    void setDirty(bool dirty);
    void setColorScheme(const ColorScheme& scheme);
    QString filePath() const { return m_path; }

    static void recordRecentPath(const QString& path);

signals:
    void activated();
    void pathChangeRequested(const QString& newPath);
    void clipboardLoadRequested();
    void saveRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void showContextMenu();

private:
    void updateStyle();

    QString m_path;
    QString m_caption;
    bool m_active = false;
    bool m_dirty = false;
    ColorScheme m_scheme;

    QLineEdit* m_edPath = nullptr;
    QToolButton* m_btnMenu = nullptr;
};

}  // namespace winmerge
