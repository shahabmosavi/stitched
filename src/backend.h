#pragma once

#include <QObject>
#include <QProcess>
#include <QTemporaryDir>
#include <memory>

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString folder READ folder NOTIFY changed)
    Q_PROPERTY(QStringList clips READ clips NOTIFY changed)
    Q_PROPERTY(QString output READ output NOTIFY changed)
    Q_PROPERTY(QString music READ music NOTIFY changed)
    Q_PROPERTY(QString video READ video NOTIFY changed)
    Q_PROPERTY(QString soundtrackVideo READ soundtrackVideo NOTIFY changed)
    Q_PROPERTY(bool addingMusic READ addingMusic NOTIFY changed)
    Q_PROPERTY(bool splitting READ splitting NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(int completed READ completed NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    Backend();
    ~Backend() override;

    QString folder() const { return m_folder; }
    QStringList clips() const { return m_clips; }
    QString output() const { return m_output; }
    QString music() const { return m_music; }
    QString video() const { return m_video; }
    QString soundtrackVideo() const { return m_soundtrackVideo; }
    bool splitting() const { return m_operation == Operation::Split; }
    bool addingMusic() const { return m_operation == Operation::AddMusic; }
    bool busy() const { return bool(m_work); }
    int completed() const { return m_index; }
    QString error() const { return m_error; }

    Q_INVOKABLE void chooseFolder();
    Q_INVOKABLE void chooseMusic();
    Q_INVOKABLE void chooseVideo();
    Q_INVOKABLE void chooseSoundtrackVideo();
    Q_INVOKABLE void setSoundtrackVideo(const QString &path);
    Q_INVOKABLE void addMusic();
    Q_INVOKABLE void setVideo(const QString &path);
    Q_INVOKABLE void split(int seconds);
    Q_INVOKABLE void setMusic(const QString &path);
    Q_INVOKABLE void setFolder(const QString &folder);
    Q_INVOKABLE void start(int speed, const QString &destination = {}, bool includeMusic = true);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void showOutput();

signals:
    void changed();
    void finished(bool success);

private slots:
    void pickerResponse(uint response, const QVariantMap &results);

private:
    enum class Picker { Folder, Music, Video, SoundtrackVideo };
    enum class Operation { Timelapse, Split, AddMusic };
    void openPicker(Picker picker, const QString &title);
    void reportPickerError();
    bool prepareOutput();
    QStringList musicInput() const;
    QStringList musicEncoding() const;
    void next();
    void finish(const QString &error);
    QString m_folder, m_output, m_destination, m_error, m_stderr, m_request, m_music;
    QString m_video, m_soundtrackVideo;
    Picker m_picker = Picker::Folder;
    Operation m_operation = Operation::Timelapse;
    QStringList m_clips;
    std::unique_ptr<QTemporaryDir> m_work;
    QProcess m_process;
    int m_index = 0, m_speed = 10;
    bool m_cancelled = false;
    bool m_useMusic = false;
};
