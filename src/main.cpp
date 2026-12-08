#include <QCommandLineParser>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTextStream>
#include <QTimer>

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

#include "backend.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    const QString command = argc > 1 ? QString::fromLocal8Bit(argv[1]) : "open";
    if (command != "open") {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        qputenv("QT_QPA_PLATFORMTHEME", "generic");
    }
    QGuiApplication app(argc, argv);
    app.setApplicationName("stitched");
    app.setApplicationVersion("0.4.0");

    // Matches the window to stitched.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon.
    app.setDesktopFileName("stitched");
    app.setWindowIcon(QIcon::fromTheme("stitched"));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    QCommandLineParser parser;
    parser.setApplicationDescription("Create a timelapse or split a video into shorter clips.");
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument("command", "open, export FOLDER, split VIDEO, music VIDEO, or skill install");
    const QCommandLineOption speed("speed", "Playback multiplier (1–120).", "multiplier", "10");
    const QCommandLineOption output("output", "New MP4 file to write.", "filename");
    const QCommandLineOption music("music", "Optional music file to loop or trim.", "filename");
    const QCommandLineOption minutes("minutes", "Clip length in minutes (1–1440).", "minutes", "1");
    const QCommandLineOption json("json", "Print the result as JSON.");
    parser.addOptions({speed, output, music, minutes, json});
    parser.process(app);
    const auto args = parser.positionalArguments();
    auto report = [&parser, &json](const QString &path) {
        QTextStream stream(stdout);
        if (parser.isSet(json))
            stream << QJsonDocument(QJsonObject{{"output", path}}).toJson(QJsonDocument::Compact).constData();
        else
            stream << path;
        stream << Qt::endl;
    };

    if (args == QStringList{"skill", "install"}) {
        QString codexDirectory = qEnvironmentVariable("CODEX_HOME");
        if (codexDirectory.isEmpty())
            codexDirectory = QDir::homePath() + "/.codex";
        const QString directory = QDir(codexDirectory).filePath("skills/stitched");
        const QString path = QDir(directory).filePath("SKILL.md");
        QFile bundled(":/SKILL.md");
        QSaveFile file(path);
        QFile existing(path);
        bool installed = false;
        if (bundled.open(QIODevice::ReadOnly)) {
            const auto bytes = bundled.readAll();
            if (existing.open(QIODevice::ReadOnly))
                installed = existing.readAll() == bytes;
            else if (!QFileInfo::exists(path) && QDir().mkpath(directory) && file.open(QIODevice::WriteOnly))
                installed = file.write(bytes) == bytes.size() && file.commit();
        }
        if (!installed) {
            QTextStream(stderr) << "Could not install skill at " << path << Qt::endl;
            return 1;
        }
        report(path);
        return 0;
    }

    Backend backend;
    const bool split = args.size() == 2 && args.first() == "split";
    const bool addMusic = args.size() == 2 && args.first() == "music";
    if (args.size() == 2 && (split || addMusic || args.first() == "export")) {
        if (split) {
            const int length = parser.value(minutes).toInt();
            if (length < 1 || length > 1440) {
                QTextStream(stderr) << "Choose a clip length between 1 and 1440 minutes." << Qt::endl;
                return 1;
            }
            backend.setVideo(args.at(1));
            QTimer::singleShot(0, &app, [&backend, length] { backend.split(length * 60); });
        } else if (addMusic) {
            if (parser.value(music).isEmpty()) {
                QTextStream(stderr) << "Choose a music filename with --music." << Qt::endl;
                return 1;
            }
            backend.setSoundtrackVideo(args.at(1));
            backend.setMusic(parser.value(music));
            QTimer::singleShot(0, &backend, &Backend::addMusic);
        } else {
            const QString path = parser.value(output);
            if (parser.isSet(output) && !path.endsWith(".mp4", Qt::CaseInsensitive)) {
                QTextStream(stderr) << "Choose an output filename ending in .mp4." << Qt::endl;
                return 1;
            }
            backend.setFolder(args.at(1));
            if (!backend.error().isEmpty()) {
                QTextStream(stderr) << backend.error() << Qt::endl;
                return 1;
            }
            if (parser.isSet(music)) {
                if (parser.value(music).isEmpty()) {
                    QTextStream(stderr) << "Choose a music filename." << Qt::endl;
                    return 1;
                }
                backend.setMusic(parser.value(music));
            }
            const int multiplier = parser.value(speed).toInt();
            QTimer::singleShot(0, &app, [&backend, path, multiplier] { backend.start(multiplier, path); });
        }
        QObject::connect(&backend, &Backend::finished, &app, [&](bool success) {
            if (success)
                report(backend.output());
            else
                QTextStream(stderr) << backend.error() << Qt::endl;
            app.exit(success ? 0 : 1);
        });
        return app.exec();
    }
    if (!args.isEmpty() && args != QStringList{"open"}) {
        QTextStream(stderr) << parser.helpText();
        return 1;
    }

    Theme theme;

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    return app.exec();
}
