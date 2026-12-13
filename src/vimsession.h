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
  signals:
    void ready();
    void failed(QString reason);
    void warning(QString reason);
    void redraw(QVariantList events);
    void message(QString name, QVariantList args);
  private:
    void launch(bool clean);
    void fail(QString error);
    QProcess process;
    QTemporaryDir state;
    QTimer timeout;
    QByteArray pending;
    bool running = false;
};
