#include "backend.h"

#include <QCollator>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QUuid>
#include <QUrl>
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>

namespace {
const QString portal = "org.freedesktop.portal.Desktop";
const QString chooserInterface = "org.freedesktop.portal.FileChooser";
const QString requestInterface = "org.freedesktop.portal.Request";
}

Backend::Backend() {
    connect(&m_process, &QProcess::readyReadStandardError, this, [this] {
        m_stderr = (m_stderr + QString::fromUtf8(m_process.readAllStandardError())).right(1800);
    });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(tr("Could not start FFmpeg. Check that it is installed."));
    });
    connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (m_cancelled)
            return finish({});
        if (code || status != QProcess::NormalExit) {
            if (splitting())
                return finish(tr("Could not split %1. %2").arg(QFileInfo(m_video).fileName(), m_stderr.trimmed()));
            const QString name = m_clips.value(m_index, QFileInfo(m_destination).fileName());
            if ((addingMusic() || m_index >= m_clips.size()) && m_useMusic)
                return finish(tr("Could not add music from %1. %2")
                              .arg(QFileInfo(m_music).fileName(), m_stderr.trimmed()));
            return finish(tr("Could not process %1. %2").arg(name, m_stderr.trimmed()));
        }
        if (splitting()) {
            const QDir parent(QFileInfo(m_video).absolutePath());
            if (QDir(m_work->path()).entryList({"clip-*.mp4"}, QDir::Files).isEmpty())
                return finish(tr("The input video did not produce any clips."));

            // Publish all clips together. A concurrent split gets the next available folder.
            const QByteArray source = QFile::encodeName(m_work->path());
            for (int serial = 1; ; ++serial) {
                const QString name = serial == 1 ? "split-clips" : QString("split-clips-%1").arg(serial);
                const QString target = parent.filePath(name);
                if (::renameat2(AT_FDCWD, source.constData(), AT_FDCWD,
                                QFile::encodeName(target).constData(), RENAME_NOREPLACE) == 0) {
                    m_work->setAutoRemove(false);
                    m_output = target;
                    return finish({});
                }
                if (errno != EEXIST)
                    return finish(tr("Could not publish the clips in %1.").arg(parent.path()));
            }
        }
        if (!addingMusic() && m_index < m_clips.size()) {
            ++m_index;
            emit changed();
            return next();
        }

        // Link the finished file into place atomically without replacing an existing file.
        if (::link(QFile::encodeName(m_work->filePath("result.mp4")).constData(),
                   QFile::encodeName(m_destination).constData()) != 0)
            return finish(tr("Could not publish %1. Check permissions or choose a new filename.").arg(m_destination));
        m_output = m_destination;
        finish({});
    });
}

Backend::~Backend() {
    m_process.disconnect(this);
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished();
    }
}

void Backend::chooseFolder() {
    openPicker(Picker::Folder, tr("Choose a video folder"));
}

void Backend::chooseMusic() {
    openPicker(Picker::Music, tr("Choose a music file"));
}

void Backend::setMusic(const QString &path) {
    if (busy())
        return;
    m_music = path.isEmpty() ? QString() : QFileInfo(path).absoluteFilePath();
    if (addingMusic())
        m_output.clear();
    m_error.clear();
    emit changed();
}

void Backend::chooseVideo() {
    openPicker(Picker::Video, tr("Choose a video file"));
}

void Backend::chooseSoundtrackVideo() {
    openPicker(Picker::SoundtrackVideo, tr("Choose a video file"));
}

void Backend::setSoundtrackVideo(const QString &path) {
    if (busy())
        return;
    m_soundtrackVideo = path.isEmpty() ? QString() : QFileInfo(path).absoluteFilePath();
    m_error.clear();
    if (addingMusic())
        m_output.clear();
    emit changed();
}

void Backend::setVideo(const QString &path) {
    if (busy())
        return;
    m_video = path.isEmpty() ? QString() : QFileInfo(path).absoluteFilePath();
    m_error.clear();
    if (splitting())
        m_output.clear();
    emit changed();
}

void Backend::reportPickerError() {
    m_error = tr("The desktop picker is unavailable. Enter the path directly.");
    emit changed();
}

void Backend::openPicker(Picker picker, const QString &title) {
    if (busy() || !m_request.isEmpty())
        return;

    m_picker = picker;
    auto bus = QDBusConnection::sessionBus();
    QString sender = bus.baseService().mid(1);
    sender.replace('.', '_');
    const QString token = "stitched_" + QUuid::createUuid().toString(QUuid::Id128);
    m_request = "/org/freedesktop/portal/desktop/request/" + sender + "/" + token;
    if (!bus.connect(portal, m_request, requestInterface, "Response", this,
                     SLOT(pickerResponse(uint,QVariantMap)))) {
        m_request.clear();
        reportPickerError();
        return;
    }

    auto message = QDBusMessage::createMethodCall(portal, "/org/freedesktop/portal/desktop",
                                                  chooserInterface, "OpenFile");
    message << QString() << title
            << QVariantMap{{"directory", picker == Picker::Folder}, {"handle_token", token}};
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, token](QDBusPendingCallWatcher *call) {
        const QDBusPendingReply<QDBusObjectPath> reply = *call;
        call->deleteLater();
        if (m_request.endsWith('/' + token) && (reply.isError() || reply.value().path() != m_request)) {
            pickerResponse(2, {});
        }
    });
}

void Backend::pickerResponse(uint response, const QVariantMap &results) {
    QDBusConnection::sessionBus().disconnect(portal, m_request, requestInterface, "Response",
                                             this, SLOT(pickerResponse(uint,QVariantMap)));
    m_request.clear();
    const auto uris = qdbus_cast<QStringList>(results.value("uris"));
    if (response == 0 && !uris.isEmpty()) {
        const QString path = QUrl(uris.first()).toLocalFile();
        switch (m_picker) {
        case Picker::Folder: setFolder(path); break;
        case Picker::Music: setMusic(path); break;
        case Picker::Video: setVideo(path); break;
        case Picker::SoundtrackVideo: setSoundtrackVideo(path); break;
        }
    } else if (response == 2) {
        reportPickerError();
    }
}

void Backend::setFolder(const QString &folder) {
    if (busy())
        return;

    const QFileInfo info(folder);
    m_folder = folder.isEmpty() ? QString() : info.absoluteFilePath();
    m_clips.clear();
    if (m_operation == Operation::Timelapse)
        m_output.clear();
    m_error.clear();
    m_index = 0;
    if (!folder.isEmpty() && (!info.isDir() || !info.isReadable())) {
        m_error = tr("Choose a readable folder.");
    } else if (!folder.isEmpty()) {
        const QStringList extensions{"mp4", "mov", "mkv", "webm", "avi", "m4v", "mts",
                                     "m2ts", "mpg", "mpeg", "3gp", "wmv", "ts", "mxf", "flv"};
        const auto entries = QDir(m_folder).entryInfoList(QDir::Files, QDir::NoSort);
        for (const auto &entry : entries) {
            if (extensions.contains(entry.suffix().toLower()))
                m_clips.append(entry.fileName());
        }

        QCollator collator(QLocale(QLocale::English));
        collator.setNumericMode(true);
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        std::sort(m_clips.begin(), m_clips.end(), [&collator](const QString &left, const QString &right) {
            const int result = collator.compare(left, right);
            return result == 0 ? left < right : result < 0;
        });
    }
    emit changed();
}

void Backend::start(int speed, const QString &destination, bool includeMusic) {
    if (busy())
        return;

    m_output.clear();
    m_cancelled = false;
    m_operation = Operation::Timelapse;
    m_useMusic = includeMusic && !m_music.isEmpty();
    if (m_clips.isEmpty())
        return finish(tr("No supported videos found in this folder."));
    if (speed < 1 || speed > 120)
        return finish(tr("Choose a speed between 1× and 120×."));
    if (QStandardPaths::findExecutable("ffmpeg").isEmpty())
        return finish(tr("Could not start FFmpeg. Check that it is installed."));

    if (m_useMusic) {
        const QFileInfo track(m_music);
        if (!track.isFile() || !track.isReadable())
            return finish(tr("Choose a readable music file."));
    }

    if (destination.isEmpty()) {
        const QDir folder(m_folder);
        if (!folder.mkpath("timelapse-exports"))
            return finish(tr("Could not create the export folder in %1.").arg(m_folder));
        m_destination = folder.filePath("timelapse-exports/timelapse.mp4");
        for (int serial = 2; QFileInfo::exists(m_destination); ++serial)
            m_destination = folder.filePath(QString("timelapse-exports/timelapse-%1.mp4").arg(serial));
    } else {
        m_destination = QFileInfo(destination).absoluteFilePath();
        if (QFileInfo::exists(m_destination))
            return finish(tr("This output already exists. Choose a new filename."));
    }
    if (!prepareOutput())
        return;

    m_speed = speed;
    m_index = 0;
    emit changed();
    next();
}

bool Backend::prepareOutput() {
    m_work = std::make_unique<QTemporaryDir>(QFileInfo(m_destination).absolutePath() + "/.stitched-XXXXXX");
    if (!m_work->isValid()) {
        finish(tr("Could not create temporary files next to %1.").arg(m_destination));
        return false;
    }
    m_error.clear();
    m_stderr.clear();
    return true;
}

QStringList Backend::musicInput() const {
    if (!m_useMusic)
        return {};
    return {"-stream_loop", "-1", "-i", m_music};
}

QStringList Backend::musicEncoding() const {
    if (!m_useMusic)
        return {};
    return {"-map", "1:a:0", "-c:a", "aac", "-b:a", "192k", "-shortest"};
}

void Backend::addMusic() {
    if (busy())
        return;

    m_output.clear();
    m_cancelled = false;
    m_operation = Operation::AddMusic;
    m_useMusic = true;
    const QFileInfo video(m_soundtrackVideo);
    if (!video.isFile() || !video.isReadable())
        return finish(tr("Choose a readable video file."));
    const QFileInfo track(m_music);
    if (!track.isFile() || !track.isReadable())
        return finish(tr("Choose a readable music file."));

    const QDir folder(video.absolutePath());
    const QString stem = video.completeBaseName().left(120) + "-with-music";
    m_destination = folder.filePath(stem + ".mp4");
    for (int serial = 2; QFileInfo::exists(m_destination); ++serial)
        m_destination = folder.filePath(stem + "-" + QString::number(serial) + ".mp4");
    if (!prepareOutput())
        return;

    QStringList args{"-nostdin", "-hide_banner", "-loglevel", "error", "-xerror", "-n", "-i", m_soundtrackVideo};
    args << musicInput() << "-map" << "0:V:0"
         << "-vf" << "pad=ceil(iw/2)*2:ceil(ih/2)*2" << "-pix_fmt" << "yuv420p"
         << "-c:v" << "libx264" << "-preset" << "veryfast" << "-crf" << "20" << "-threads" << "4"
         << "-fps_mode" << "vfr" << musicEncoding()
         << "-movflags" << "+faststart" << m_work->filePath("result.mp4");
    m_process.setWorkingDirectory({});
    m_process.start("ffmpeg", args);
    emit changed();
}

void Backend::split(int seconds) {
    if (busy())
        return;

    m_output.clear();
    m_cancelled = false;
    m_operation = Operation::Split;
    const QFileInfo input(m_video);
    if (!input.isFile() || !input.isReadable())
        return finish(tr("Choose a readable video file."));
    if (seconds < 1 || seconds > 86400)
        return finish(tr("Choose a clip length from one second to 24 hours."));

    m_work = std::make_unique<QTemporaryDir>(input.absolutePath() + "/.stitched-XXXXXX");
    if (!m_work->isValid())
        return finish(tr("Could not create temporary files next to %1.").arg(m_video));

    const QString interval = QString::number(seconds);
    // Force an independently decodable frame at each cut, including between input keyframes.
    // Disable B-frames so decode timestamps do not slip into the preceding clip.
    const QStringList args{
        "-nostdin", "-hide_banner", "-loglevel", "error", "-xerror", "-n",
        "-i", m_video, "-map", "0:V:0", "-map", "0:a:0?",
        "-vf", "pad=ceil(iw/2)*2:ceil(ih/2)*2", "-pix_fmt", "yuv420p",
        "-c:v", "libx264", "-preset", "veryfast", "-crf", "20", "-threads", "4",
        "-bf", "0", "-fps_mode", "vfr", "-force_key_frames", "expr:gte(t,n_forced*" + interval + ")",
        "-c:a", "aac", "-b:a", "192k", "-f", "segment", "-segment_time", interval,
        "-reset_timestamps", "1", "-segment_start_number", "1",
        "-segment_format_options", "movflags=+faststart", "clip-%03d.mp4"
    };
    m_error.clear();
    m_stderr.clear();
    m_process.setWorkingDirectory(m_work->path());
    m_process.start("ffmpeg", args);
    emit changed();
}

void Backend::next() {
    QStringList args{"-nostdin", "-hide_banner", "-loglevel", "error", "-xerror", "-y"};
    if (m_index < m_clips.size()) {
        // Each clip has the same geometry, frame rate and codec for a lossless final join.
        // Keep at least one frame even when a clip is shorter than one sped-up frame.
        const QString filters = QString(
            "setpts=(PTS-STARTPTS)/%1,fps=30:start_time=0:round=up:eof_action=pass,"
            "scale=1920:1080:force_original_aspect_ratio=decrease:force_divisible_by=2:reset_sar=1,"
            "pad=1920:1080:(ow-iw)/2:(oh-ih)/2,format=yuv420p").arg(m_speed);
        args << "-i" << QDir(m_folder).filePath(m_clips.at(m_index))
             << "-map" << "0:V:0" << "-an" << "-sn" << "-dn" << "-map_metadata" << "-1"
             << "-filter_threads" << "2" << "-vf" << filters << "-c:v" << "libx264"
             << "-threads" << "4" << "-preset" << "veryfast" << "-crf" << "20"
             << m_work->filePath(QString("%1.mp4").arg(m_index));
    } else {
        QFile list(m_work->filePath("clips.txt"));
        QByteArray contents;
        for (int index = 0; index < m_index; ++index)
            contents += "file " + QByteArray::number(index) + ".mp4\n";
        if (!list.open(QIODevice::WriteOnly) || list.write(contents) != contents.size() || !list.flush())
            return finish(tr("Could not write the temporary clip list."));

        args << "-f" << "concat" << "-i" << list.fileName();
        args << musicInput() << "-map" << "0:v:0" << "-c:v" << "copy" << musicEncoding();
        args << "-movflags" << "+faststart" << m_work->filePath("result.mp4");
    }
    m_stderr.clear();
    m_process.setWorkingDirectory({});
    m_process.start("ffmpeg", args);
}

void Backend::finish(const QString &error) {
    m_work.reset();
    m_error = error;
    emit changed();
    emit finished(!m_cancelled && error.isEmpty());
}

void Backend::cancel() {
    if (busy()) {
        m_cancelled = true;
        m_process.kill();
    }
}

void Backend::showOutput() {
    if (!m_output.isEmpty() && !QDesktopServices::openUrl(QUrl::fromLocalFile(m_output))) {
        m_error = tr("Could not open %1.").arg(m_output);
        emit changed();
    }
}
