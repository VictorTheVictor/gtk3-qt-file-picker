/* gtk-qt-file-dialog: Qt's file dialog as a program of its own, for GTK.
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * GTK (gtk/gtkqtfiledialog.c) starts it with a socket as its
 * standard input, and writes what the application wants, one "KEY=VALUE" a line
 * with values escaped as in URIs, then "show". Answers go back the same way:
 * "file" and "folder" (URIs) and "filter" (a number), then "accept" or "cancel".
 * Later lines: "raise". The end of the input ends the program.
 *
 * Which dialog appears is Qt's matter: the desktop's (KDE's, LXQt's) if its
 * platform theme brings one, otherwise Qt's own. */
#include <QApplication>
#include <QDir>
#include <QFileDialog>
#include <QMimeDatabase>
#include <QMimeType>
#include <QRegularExpression>
#include <QSettings>
#include <QSocketNotifier>
#include <QTimer>
#include <QUrl>
#include <QWindow>
#include <cerrno>
#include <unistd.h>
#ifdef HAVE_KWINDOWSYSTEM
#include <KWindowSystem>
#endif

namespace {

struct Filter {
    QString name;
    QStringList globs;
};

struct Request {
    QString mode, title, name, windowClass, parent, accept, fileName;
    QUrl folder;
    QList<QUrl> select, shortcuts;
    QStringList schemes;
    QList<Filter> filters;
    int selectedFilter = -1;
    bool modal = false, multiple = false, hidden = false, confirm = false, noNewFolders = false;
};

/* Lines from standard input, as they come */
class Input
{
public:
    /* false at the end */
    bool readMore()
    {
        char buffer[4096];
        ssize_t count;
        do
            count = read(STDIN_FILENO, buffer, sizeof buffer);
        while (count < 0 && errno == EINTR);
        if (count <= 0)
            return false;
        m_data.append(buffer, int(count));
        return true;
    }

    bool takeLine(QByteArray *line)
    {
        const int end = m_data.indexOf('\n');
        if (end < 0)
            return false;
        *line = m_data.left(end);
        m_data.remove(0, end + 1);
        return true;
    }

private:
    QByteArray m_data;
};

void say(const QByteArray &key, const QString &value = QString())
{
    QByteArray line = key;
    if (!value.isNull())
        line += '=' + QUrl::toPercentEncoding(value, " /:");
    line += '\n';
    for (const char *at = line.constData(), *end = at + line.size(); at < end;) {
        const ssize_t count = write(STDIN_FILENO, at, size_t(end - at));
        if (count > 0)
            at += count;
        else if (errno != EINTR)
            return;
    }
}

/* "*.[jJ][pP][gG]", as applications write for GTK, is "*.jpg" for Qt, which ignores case. */
QString plainGlob(QString glob)
{
    static const QRegularExpression either(QStringLiteral("\\[(\\w)(\\w)\\]"));
    int at = 0;
    for (QRegularExpressionMatch match = either.match(glob, at); match.hasMatch(); match = either.match(glob, at)) {
        const QString letter = match.captured(1).toLower();
        at = int(match.capturedStart());
        if (letter == match.captured(2).toLower()) {
            glob.replace(at, match.capturedLength(), letter);
            at++;
        } else {
            at = int(match.capturedEnd());
        }
    }
    return glob;
}

QStringList mimeGlobs(const QString &wanted)
{
    const QMimeDatabase database;
    QStringList globs;
    if (wanted == QLatin1String("*") || wanted == QLatin1String("*/*") || wanted == QLatin1String("application/octet-stream"))
        return { QStringLiteral("*") };
    if (wanted.endsWith(QLatin1String("/*"))) {
        const QString family = wanted.left(wanted.size() - 1);
        for (const QMimeType &type : database.allMimeTypes())
            if (type.name().startsWith(family))
                globs += type.globPatterns();
        return globs;
    }
    /* And the types that are kinds of it: text/plain means the source files too. */
    const QMimeType type = database.mimeTypeForName(wanted);
    if (!type.isValid())
        return globs;
    globs = type.globPatterns();
    for (const QMimeType &other : database.allMimeTypes())
        if (other.name() != type.name() && other.inherits(type.name()))
            globs += other.globPatterns();
    return globs;
}

Request readRequest(Input *input)
{
    Request r;
    QByteArray line;
    for (;;) {
        while (!input->takeLine(&line))
            if (!input->readMore())
                _exit(1);
        if (line == "show")
            return r;
        const int split = line.indexOf('=');
        const QByteArray key = line.left(split);
        const QString value = QUrl::fromPercentEncoding(line.mid(split + 1));
        if (key == "mode")
            r.mode = value;
        else if (key == "title")
            r.title = value;
        else if (key == "name")
            r.name = value;
        else if (key == "class")
            r.windowClass = value;
        else if (key == "parent")
            r.parent = value;
        else if (key == "accept")
            r.accept = value;
        else if (key == "file-name")
            r.fileName = value;
        else if (key == "folder")
            r.folder = QUrl(value);
        else if (key == "select")
            r.select += QUrl(value);
        else if (key == "shortcut")
            r.shortcuts += QUrl(value);
        else if (key == "scheme")
            r.schemes += value;
        else if (key == "filter")
            r.filters += Filter{ value, {} };
        else if (key == "glob" && !r.filters.isEmpty())
            r.filters.last().globs += plainGlob(value);
        else if (key == "mime" && !r.filters.isEmpty())
            r.filters.last().globs += mimeGlobs(value);
        else if (key == "selected-filter")
            r.selectedFilter = value.toInt();
        else if (key == "modal")
            r.modal = true;
        else if (key == "multiple")
            r.multiple = true;
        else if (key == "hidden")
            r.hidden = true;
        else if (key == "confirm")
            r.confirm = true;
        else if (key == "no-new-folders")
            r.noNewFolders = true;
    }
}

/* Qt's "Name (*.a *.b)" for each filter, all different */
QStringList nameFilters(const Request &r)
{
    static const QRegularExpression patterns(QStringLiteral("\\s*\\([^()]*[*.][^()]*\\)\\s*$"));
    QStringList names;
    for (const Filter &filter : r.filters) {
        QStringList globs = filter.globs;
        globs.removeDuplicates();
        if (globs.isEmpty() || globs.contains(QStringLiteral("*")) || globs.contains(QStringLiteral("*.*")))
            globs = QStringList{ QStringLiteral("*") };
        QString label = filter.name;
        label.remove(patterns);
        if (label.isEmpty())
            label = globs.join(QLatin1Char(' '));
        label.replace(QLatin1Char('('), QLatin1Char('[')).replace(QLatin1Char(')'), QLatin1Char(']'));
        QString name = label + QLatin1String(" (") + globs.join(QLatin1Char(' ')) + QLatin1Char(')');
        for (int i = 2; names.contains(name); i++)
            name = QStringLiteral("%1 %2 (%3)").arg(label).arg(i).arg(globs.join(QLatin1Char(' ')));
        names += name;
    }
    return names;
}

QWidget *visibleDialog()
{
    for (QWidget *w : QApplication::topLevelWidgets())
        if (w->isVisible() && w->isWindow() && !w->testAttribute(Qt::WA_DontShowOnScreen) && w->windowHandle())
            return w;
    return nullptr;
}

} // namespace

int main(int argc, char **argv)
{
    Input input;
    const Request r = readRequest(&input);

    /* The windows are the application's to the window manager and the task bar. */
    const QByteArray instance = r.name.toLocal8Bit();
    if (!instance.isEmpty())
        qputenv("RESOURCE_NAME", instance);
    QCoreApplication::setApplicationName(r.windowClass.isEmpty() ? r.name : r.windowClass);
    QApplication app(argc, argv);
    if (!r.name.isEmpty())
        QGuiApplication::setDesktopFileName(r.name);
    app.setQuitOnLastWindowClosed(false);
    {
        QWindow first; /* The class is taken from the first window; */
        first.create();
    }
    /* then the name is this program's, whose settings must not be the application's. */
    QCoreApplication::setApplicationName(QStringLiteral("gtk-qt-file-dialog"));
    QGuiApplication::setApplicationDisplayName(QString());

    QSettings settings(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("gtk-qt-file-dialog"), QStringLiteral("state"));
    QFileDialog dialog;
    const bool saving = r.mode == QLatin1String("save") || r.mode == QLatin1String("create-folder");
    const bool folders = r.mode == QLatin1String("folder");

    /* How Qt's own dialog looked last; first, because it is also a folder and places. */
    dialog.restoreState(settings.value(QStringLiteral("dialog")).toByteArray());
    const QSize size = settings.value(QStringLiteral("size")).toSize();
    if (size.isValid())
        dialog.resize(size);

    if (!r.title.isEmpty())
        dialog.setWindowTitle(r.title);
    dialog.setAcceptMode(saving ? QFileDialog::AcceptSave : QFileDialog::AcceptOpen);
    dialog.setFileMode(folders ? QFileDialog::Directory : saving ? QFileDialog::AnyFile
                       : r.multiple ? QFileDialog::ExistingFiles : QFileDialog::ExistingFile);
    dialog.setOption(QFileDialog::ShowDirsOnly, folders);
    /* As GTK: only if the application asked for it, and not for folders */
    dialog.setOption(QFileDialog::DontConfirmOverwrite, !r.confirm || r.mode == QLatin1String("create-folder"));
    dialog.setOption(QFileDialog::ReadOnly, r.noNewFolders && !saving);
    if (r.hidden)
        dialog.setFilter(dialog.filter() | QDir::Hidden);
    dialog.setSupportedSchemes(r.schemes.isEmpty() ? QStringList{ QStringLiteral("file") } : r.schemes);
    if (!r.accept.isEmpty()) {
        /* Mnemonics: "_" there, "&" here */
        QString label = r.accept;
        label.replace(QLatin1Char('&'), QLatin1String("&&")).replace(QLatin1String("__"), QString(QChar(1)));
        label.replace(QLatin1Char('_'), QLatin1Char('&')).replace(QChar(1), QLatin1Char('_'));
        dialog.setLabelText(QFileDialog::Accept, label);
    }
    QList<QUrl> added; /* The application's places, for this time only */
    if (!r.shortcuts.isEmpty()) {
        QList<QUrl> places = dialog.sidebarUrls();
        for (const QUrl &place : r.shortcuts)
            if (!places.contains(place) && !added.contains(place))
                added += place;
        dialog.setSidebarUrls(places + added);
    }

    const QStringList filters = folders || r.mode == QLatin1String("create-folder") ? QStringList() : nameFilters(r);
    if (!filters.isEmpty()) {
        dialog.setNameFilters(filters);
        int longest = 0;
        for (const QString &name : filters)
            longest = qMax(longest, int(name.size()));
        dialog.setOption(QFileDialog::HideNameFilterDetails, longest > 80);
        if (r.selectedFilter >= 0 && r.selectedFilter < filters.size())
            dialog.selectNameFilter(filters[r.selectedFilter]);
    }

    /* The application's folder, or the last one */
    QUrl folder = r.folder;
    if (folder.isEmpty()) {
        folder = settings.value(QStringLiteral("folder")).toUrl();
        if (!folder.isLocalFile() || !QDir(folder.toLocalFile()).exists())
            folder = QUrl::fromLocalFile(QDir::homePath());
    }
    if (folders && r.select.size() == 1)
        folder = r.select.first();
    dialog.setDirectoryUrl(folder);
    if (saving && !r.fileName.isEmpty())
        dialog.selectFile(r.fileName);
    if (!saving && !folders)
        for (const QUrl &url : r.select)
            dialog.selectUrl(url);
    /* Over the application's window */
    if (r.modal)
        dialog.setWindowModality(Qt::WindowModal);
    const bool x11 = r.parent.startsWith(QLatin1String("x11:")) && QGuiApplication::platformName() == QLatin1String("xcb");
    bool ok = false;
    const WId id = x11 ? WId(r.parent.mid(4).toULongLong(&ok, 16)) : 0;
    if (ok && id) {
        dialog.winId();
        dialog.windowHandle()->setTransientParent(QWindow::fromWinId(id));
    }
#ifdef HAVE_KWINDOWSYSTEM
    if (r.parent.startsWith(QLatin1String("wayland:")) && QGuiApplication::platformName() == QLatin1String("wayland"))
        QTimer::singleShot(0, &dialog, [&] {
            if (QWidget *shown = visibleDialog())
                KWindowSystem::setMainWindow(shown->windowHandle(), r.parent.mid(8));
        });
#endif

    QObject::connect(&dialog, &QDialog::finished, &app, [&](int result) {
        const QList<QUrl> urls = dialog.selectedUrls();
        const QString nameFilter = dialog.selectedNameFilter();
        QList<QUrl> places = dialog.sidebarUrls();
        for (const QUrl &place : added)
            places.removeAll(place);
        dialog.setSidebarUrls(places);
        settings.setValue(QStringLiteral("dialog"), dialog.saveState());
        settings.setValue(QStringLiteral("size"), dialog.size());
        if (result != QDialog::Accepted || urls.isEmpty()) {
            say("cancel");
            app.quit();
            return;
        }
        const QUrl parent = folders ? urls.first() : urls.first().adjusted(QUrl::RemoveFilename);
        settings.setValue(QStringLiteral("folder"), parent);
        settings.sync();
        for (const QUrl &url : urls)
            say("file", QString::fromLatin1(url.toEncoded()));
        say("folder", QString::fromLatin1(parent.toEncoded()));
        const int filter = int(filters.indexOf(nameFilter));
        if (filter >= 0)
            say("filter", QString::number(filter));
        say("accept");
        app.quit();
    });

    QSocketNotifier more(STDIN_FILENO, QSocketNotifier::Read);
    QObject::connect(&more, &QSocketNotifier::activated, &app, [&] {
        QByteArray line;
        if (!input.readMore())
            _exit(0); /* GTK hid its dialog, or the application ended. */
        while (input.takeLine(&line))
            if (QWidget *shown = line == "raise" ? visibleDialog() : nullptr) {
                shown->raise();
                shown->activateWindow();
            }
    });

    dialog.show();
    return app.exec();
}
