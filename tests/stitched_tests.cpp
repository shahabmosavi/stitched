#include "../src/backend.h"
#include "../src/theme.h"
#include "../src/translator.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>

class StitchedTests : public QObject {
    Q_OBJECT

private slots:
    void exportFromWindow() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        makeClip(dir.filePath("Clip 10.mp4"), "blue", "72x128", "24", "2");
        makeClip(dir.filePath("Clip 2.mkv"), "red", "160x90", "30", "2");
        makeClip(dir.filePath("Clip 11.mp4"), "green", "160x90", "30", "0.04");

        Backend backend;
        Theme theme(dir.path());
        Translator translator(dir.filePath("language"));
        qApp->installTranslator(&translator);
        backend.setFolder(dir.path());
        QCOMPARE(backend.clips(), QStringList({"Clip 2.mkv", "Clip 10.mp4", "Clip 11.mp4"}));

        QQmlApplicationEngine engine;
        QQuickStyle::setStyle("Material");
        connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QCOMPARE(engine.rootObjects().size(), 1);
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        auto *button = window->findChild<QObject *>("exportButton");
        QVERIFY(button);
        QCOMPARE(button->property("text").toString(), QString("Export MP4"));

        if (const QString screenshot = qEnvironmentVariable("STITCHED_SCREENSHOT"); !screenshot.isEmpty()) {
            QVERIFY(QTest::qWaitForWindowExposed(window));
            QTest::qWait(150);
            QVERIFY(window->grabWindow().save(screenshot));
        }

        QFile language(dir.filePath("language"));
        QVERIFY(language.open(QIODevice::WriteOnly));
        QCOMPARE(language.write("da\n"), 3);
        language.close();
        QTRY_COMPARE(button->property("text").toString(), QString("Eksportér MP4"));
        if (const QString screenshot = qEnvironmentVariable("STITCHED_DANISH_SCREENSHOT"); !screenshot.isEmpty()) {
            QTest::qWait(150);
            QVERIFY(window->grabWindow().save(screenshot));
        }

        QSignalSpy finished(&backend, &Backend::finished);
        QTest::keyClick(window, Qt::Key_Space);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 20000);
        QVERIFY2(finished.takeFirst().first().toBool(), qPrintable(backend.error()));
        QVERIFY(QFile::exists(backend.output()));

        const auto probe = QJsonDocument::fromJson(run("ffprobe", {
            "-v", "error", "-show_entries", "format=duration:stream=codec_type,width,height,r_frame_rate",
            "-of", "json", backend.output()
        })).object();
        const auto streams = probe.value("streams").toArray();
        QCOMPARE(streams.size(), 1);
        const auto stream = streams.first().toObject();
        QCOMPARE(stream.value("width").toInt(), 1920);
        QCOMPARE(stream.value("height").toInt(), 1080);
        QCOMPARE(stream.value("r_frame_rate").toString(), QString("30/1"));
        const double duration = probe.value("format").toObject().value("duration").toString().toDouble();
        QVERIFY2(duration >= 0.42 && duration <= 0.47, qPrintable(QString::number(duration)));
        const QByteArray pixels = run("ffmpeg", {
            "-v", "error", "-i", backend.output(), "-vf", "crop=2:2,scale=1:1",
            "-pix_fmt", "rgb24", "-f", "rawvideo", "-"
        });
        QVERIFY(pixels.size() >= 39);
        QVERIFY(static_cast<unsigned char>(pixels[0]) > 180);
        QVERIFY(static_cast<unsigned char>(pixels[6 * 3 + 2]) > 180);
        QVERIFY(static_cast<unsigned char>(pixels[pixels.size() - 2]) > 100);

        const auto exported = backend.output();
        backend.start(10, exported);
        QCOMPARE(finished.size(), 1);
        QCOMPARE(finished.takeFirst().first().toBool(), false);
        QVERIFY(QFile::exists(exported));
        auto *tabs = window->findChild<QObject *>("modeTabs");
        auto *splitButton = window->findChild<QObject *>("splitButton");
        QVERIFY(tabs && splitButton);
        QVERIFY(tabs->setProperty("currentIndex", 1));
        backend.setVideo(dir.filePath("Clip 2.mkv"));
        if (const QString screenshot = qEnvironmentVariable("STITCHED_SPLIT_SCREENSHOT"); !screenshot.isEmpty()) {
            QTest::qWait(150);
            QVERIFY(window->grabWindow().save(screenshot));
        }
        QVERIFY(splitButton->property("enabled").toBool());
        QTest::keyClick(window, Qt::Key_Space);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 20000);
        QVERIFY2(finished.takeFirst().first().toBool(), qPrintable(backend.error()));
        QVERIFY(QFileInfo::exists(backend.output() + "/clip-001.mp4"));
        QVERIFY(tabs->setProperty("currentIndex", 2));
        const QString track = dir.filePath("Test music.wav");
        run("ffmpeg", {"-v", "error", "-f", "lavfi", "-i", "sine=duration=0.15", track});
        QVERIFY(QFileInfo(track).size() > 0);
        backend.setSoundtrackVideo(dir.filePath("Clip 2.mkv"));
        backend.setMusic(track);
        auto *musicButton = window->findChild<QObject *>("musicButton");
        QVERIFY(musicButton && musicButton->property("enabled").toBool());
        if (const QString screenshot = qEnvironmentVariable("STITCHED_MUSIC_SCREENSHOT"); !screenshot.isEmpty()) {
            QTest::qWait(150);
            QVERIFY(window->grabWindow().save(screenshot));
        }
        QTest::keyClick(window, Qt::Key_Space);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 20000);
        QVERIFY2(finished.takeFirst().first().toBool(), qPrintable(backend.error()));
        QCOMPARE(backend.output(), dir.filePath("Clip 2-with-music.mp4"));
        const QByteArray audioDuration = run("ffprobe", {"-v", "error", "-select_streams", "a:0",
            "-show_entries", "stream=duration", "-of", "csv=p=0", backend.output()});
        QVERIFY(qAbs(audioDuration.trimmed().toDouble() - 2.0) < 0.05);
        qApp->removeTranslator(&translator);
    }

    void fitOptionalMusic() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        makeClip(dir.filePath("clip.mp4"), "red", "160x90", "30", "2");
        Backend backend;
        backend.setFolder(dir.path());
        QSignalSpy finished(&backend, &Backend::finished);

        for (const QString &length : {QString("0.2"), QString("4")}) {
            const QString track = dir.filePath("music " + length + ".wav");
            run("ffmpeg", {"-v", "error", "-f", "lavfi", "-i",
                           "sine=frequency=440:duration=" + length, track});
            QVERIFY(QFileInfo(track).size() > 0);
            backend.setMusic(track);
            backend.start(1);
            QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 15000);
            QVERIFY2(finished.takeFirst().first().toBool(), qPrintable(backend.error()));

            const auto streams = QJsonDocument::fromJson(run("ffprobe", {
                "-v", "error", "-show_entries", "stream=codec_name,duration,nb_frames",
                "-of", "json", backend.output()
            })).object().value("streams").toArray();
            QCOMPARE(streams.size(), 2);
            QCOMPARE(streams.at(0).toObject().value("nb_frames").toString(), QString("60"));
            const auto audio = streams.at(1).toObject();
            QCOMPARE(audio.value("codec_name").toString(), QString("aac"));
            const double duration = audio.value("duration").toString().toDouble();
            QVERIFY2(qAbs(duration - 2.0) < 0.05, qPrintable(QString::number(duration)));
        }

        backend.setMusic(dir.filePath("clip.mp4"));
        backend.start(1);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 15000);
        QVERIFY(!finished.takeFirst().first().toBool());
        QVERIFY(backend.output().isEmpty());
        backend.setMusic({});
        QCOMPARE(backend.music(), QString());
    }

    void splitIntoPlayableClips() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        // A literal percent in the parent directory must not become an FFmpeg filename pattern.
        QVERIFY(QDir(dir.path()).mkdir("100%"));
        const QString path = dir.filePath("100%/source.mp4");
        run("ffmpeg", {"-v", "error", "-f", "lavfi", "-i", "testsrc2=s=160x90:r=30:d=3.2",
                       "-f", "lavfi", "-i", "sine=duration=3.2", "-c:v", "libx264", "-threads", "2",
                       "-c:a", "aac", path});
        QVERIFY(QFileInfo(path).size() > 0);

        Backend backend;
        backend.setVideo(path);
        QSignalSpy finished(&backend, &Backend::finished);
        backend.split(1);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 15000);
        QVERIFY2(finished.takeFirst().first().toBool(), qPrintable(backend.error()));
        const QString firstOutput = backend.output();
        const QDir clips(firstOutput);
        const auto files = clips.entryList({"*.mp4"}, QDir::Files);
        QCOMPARE(files, QStringList({"clip-001.mp4", "clip-002.mp4", "clip-003.mp4", "clip-004.mp4"}));
        for (int index = 0; index < files.size(); ++index) {
            const auto streams = QJsonDocument::fromJson(run("ffprobe", {
                "-v", "error", "-show_entries", "stream=codec_type,nb_frames,duration",
                "-of", "json", clips.filePath(files.at(index))
            })).object().value("streams").toArray();
            QCOMPARE(streams.size(), 2);
            QCOMPARE(streams.at(0).toObject().value("nb_frames").toString(), index < 3 ? "30" : "6");
            QCOMPARE(streams.at(1).toObject().value("codec_type").toString(), QString("audio"));
        }

        backend.split(1);
        backend.cancel();
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 15000);
        QVERIFY(!finished.takeFirst().first().toBool());
        QVERIFY(backend.output().isEmpty());
        QCOMPARE(QDir(QFileInfo(path).absolutePath()).entryList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot),
                 QStringList({"split-clips"}));

        backend.split(1);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 15000);
        QVERIFY2(finished.takeFirst().first().toBool(), qPrintable(backend.error()));
        QVERIFY(backend.output().endsWith("/split-clips-2"));
        QVERIFY(QFileInfo::exists(firstOutput + "/clip-001.mp4"));
    }

    void cancelAndRetry() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        makeClip(dir.filePath("input.mp4"), "red", "160x90", "30", "1");
        Backend backend;
        backend.setFolder(dir.path());
        QSignalSpy finished(&backend, &Backend::finished);
        backend.start(10);
        backend.cancel();
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 10000);
        QCOMPARE(finished.takeFirst().first().toBool(), false);
        QVERIFY(QDir(dir.filePath("timelapse-exports")).entryList(QDir::Files | QDir::Hidden).isEmpty());
        backend.start(10);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 10000);
        QVERIFY2(finished.takeFirst().first().toBool(), qPrintable(backend.error()));
    }

private:
    static QByteArray run(const QString &program, const QStringList &args) {
        QProcess process;
        process.start(program, args);
        if (!process.waitForFinished(15000) || process.exitCode() != 0)
            qWarning() << program << process.readAllStandardError();
        return process.readAllStandardOutput();
    }

    static void makeClip(const QString &path, const QString &color, const QString &size,
                         const QString &rate, const QString &duration) {
        run("ffmpeg", {"-v", "error", "-f", "lavfi", "-i",
                       QString("color=%1:s=%2:r=%3:d=%4").arg(color, size, rate, duration),
                       "-c:v", "libx264", "-threads", "2", path});
        QVERIFY(QFileInfo(path).size() > 0);
    }
};

QTEST_MAIN(StitchedTests)
#include "stitched_tests.moc"
