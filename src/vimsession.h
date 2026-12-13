#pragma once
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>
#include <QVariant>

class VimSession : public QObject {
    Q_OBJECT
  public:
    VimSession();
    ~VimSession() override { stop(); }
    void start();
    void stop();
    void input(QString keys);
    void receive(QByteArray data);
    void send(QString method, QVariantList args);
    void lua(QString code, QVariantList args = {});
    void setContext(QString text, bool markdown, int position = 0);
    QString text() const { return current; }
    bool flush();
    void replace(QString text);
    void paste(QString text);
    void moveCursor(int offset);
    QVariantList selection() const { return ranges; }
  signals:
    void ready();
    void failed(QString reason);
    void warning(QString reason);
    void redraw(QVariantList events);
    void message(QString name, QVariantList args);
    void edited(QString text, bool markdown);
    void cursor(int position);
    void flushed();
    void saveRequested();
    void quitRequested();

  private:
    void launch(bool clean);
    void fail(QString error);
    QProcess process;
    QTemporaryDir state;
    QTimer timeout;
    QByteArray pending;
    bool running = false;
    bool initialized = false, source = false;
    int generation = 0, serial = 0, acknowledged = 0, position = 0;
    QString current;
    QStringList queued;
    int inputBarrier = 0;
    void drainKeys();
    QVariantList ranges;
    void loadBuffer();
};
