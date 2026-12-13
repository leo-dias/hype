#include "vimsession.h"
#include <QtTest>

class VimTests : public QObject {
    Q_OBJECT
    QTemporaryDir home;
    QString config;
    void write(const QString &path, QByteArray text) {
        QVERIFY(QDir().mkpath(QFileInfo(path).path()));
        QFile f(path);
        QVERIFY(f.open(QFile::WriteOnly));
        QCOMPARE(f.write(text), text.size());
    }
  private slots:
    void initTestCase() {
        QVERIFY(home.isValid());
        qputenv("HOME", home.path().toUtf8());
        config = home.filePath(".config/hype/nvim/init.lua");
        write(home.filePath(".config/nvim/init.lua"), "error('personal init loaded')");
        qputenv("VIMINIT", "lua error('personal init loaded')");
    }
    void cleanup() { QFile::remove(config); }
    void cleanStartup() {
        VimSession v;
        QSignalSpy errors(&v, &VimSession::failed), ready(&v, &VimSession::ready), grid(&v, &VimSession::redraw);
        v.start();
        QTRY_COMPARE(ready.size(), 1);
        QTRY_VERIFY(!grid.empty());
        QVERIFY(errors.empty());
    }
    void customMapping() {
        write(config, "vim.keymap.set('n','X',function() vim.rpcnotify(1,'mapped') end)");
        VimSession v;
        QSignalSpy messages(&v, &VimSession::message), ready(&v, &VimSession::ready);
        v.start();
        QTRY_COMPARE(ready.size(), 1);
        v.input("X");
        QTRY_VERIFY(std::any_of(messages.begin(), messages.end(), [](auto m){return m[0]=="mapped";}));
    }
    void badConfig() {
        write(config, "error('bad config')");
        VimSession v;
        QSignalSpy errors(&v, &VimSession::warning), ready(&v, &VimSession::ready);
        v.start();
        QTRY_COMPARE(ready.size(), 1);
        QCOMPARE(errors.size(), 1);
        QVERIFY(errors.first().first().toString().contains("bad config"));
    }
    void partialFrame() {
        VimSession v;
        QSignalSpy messages(&v, &VimSession::message);
        v.receive(QByteArray::fromHex("9302a178"));
        QVERIFY(messages.empty());
        v.receive(QByteArray::fromHex("90"));
        QCOMPARE(messages.size(), 1);
    }
    void processExit() {
        VimSession v;
        QSignalSpy errors(&v, &VimSession::failed), ready(&v, &VimSession::ready);
        v.start();
        QTRY_COMPARE(ready.size(), 1);
        v.input(":cq!<CR>");
        QTRY_COMPARE(errors.size(), 1);
    }
};
QTEST_MAIN(VimTests)
#include "vimtests.moc"
