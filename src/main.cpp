#include "MainWindow.hpp"

#include <QApplication>
#include <QTextStream>

int main(int argc, char* argv[]) {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM") && !qEnvironmentVariableIsEmpty("DISPLAY")) {
        qputenv("QT_QPA_PLATFORM", "xcb");
    }

    bool hexMode = false;
    bool escClose = false;
    bool recursive = true;
    QString snapshotPath;
    QStringList posArgs;

    for (int i = 1; i < argc; ++i) {
        QString a = QString::fromLocal8Bit(argv[i]);
        if (a == "-h" || a == "--help") {
            QTextStream out(stdout);
            out << "LinMerge 1.0.0 — Native Linux Diff & Merge (Qt6 / C++20)\n"
                << "Usage: linmerge [options] <left> <right> [third]\n\n"
                << "Options:\n"
                << "  -h, --help         Show this help message\n"
                << "  -v, --version      Show version information\n"
                << "  --hex              Open files in Binary Hex Diff view\n"
                << "  -e                 Allow closing with Escape key\n"
                << "  -r                 Include subfolders when comparing directories\n"
                << "  -wl, -wr, -u       WinMerge CLI compatibility flags\n"
                << "  --snapshot <path>  Capture window screenshot and exit\n";
            return 0;
        } else if (a == "-v" || a == "--version") {
            QTextStream out(stdout);
            out << "LinMerge 1.0.0\n";
            return 0;
        } else if (a == "--hex") {
            hexMode = true;
        } else if (a == "-e") {
            escClose = true;
        } else if (a == "-r") {
            recursive = true;
        } else if (a == "-wl" || a == "-wr" || a == "-u") {
            // WinMerge CLI compatibility flags accepted cleanly
        } else if (a == "--snapshot" && i + 1 < argc) {
            snapshotPath = QString::fromLocal8Bit(argv[++i]);
        } else {
            posArgs.append(a);
        }
    }

    QApplication app(argc, argv);
    app.setApplicationName("LinMerge");
    app.setApplicationVersion("1.0.0");

    winmerge::MainWindow win;
    win.setRecursive(recursive);
    if (escClose) win.enableEscToClose();
    win.show();

    if (posArgs.size() == 3) {
        win.openThreeWayComparison(posArgs[0], posArgs[1], posArgs[2]);
    } else {
        for (int i = 0; i + 1 < posArgs.size(); i += 2) {
            if (hexMode) {
                win.openHexComparison(posArgs[i], posArgs[i + 1]);
            } else {
                win.openComparison(posArgs[i], posArgs[i + 1]);
            }
        }
    }

    if (!snapshotPath.isEmpty()) {
        app.processEvents();
        win.grab().save(snapshotPath);
        return 0;
    }

    return app.exec();
}
