#include "vimsession.h"
#include "deck.h"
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
    void rapidSwitch() {
        VimSession v;
        QString text;
        connect(&v,&VimSession::edited,this,[&](QString t,bool){text=t;});
        v.start();
        v.setContext("",false);
        v.input("iα😀");
        QVERIFY(v.flush());
        QCOMPARE(text,QString("α😀"));
        v.setContext("Two",false);
        v.input("A!<Esc>");
        QVERIFY(v.flush());
        QCOMPARE(text,QString("Two!"));
        v.setContext("Two",false);
        v.input("u");
        QVERIFY(v.flush());
        QCOMPARE(v.text(),QString("Two"));
    }
    void saveReopen() {
        Deck deck;
        VimSession v;
        QString path=home.filePath("deck.md");
        connect(&v,&VimSession::edited,&deck,&Deck::editSource);
        connect(&v,&VimSession::saveRequested,this,[&]{ QVERIFY(deck.savePath(path)); });
        QSignalSpy quit(&v,&VimSession::quitRequested);
        v.start();
        v.setContext("# Hi",true);
        v.input("A!<Esc>:w<CR>");
        QTRY_VERIFY(QFile::exists(path));
        Deck reopened;
        QVERIFY(reopened.loadPath(path,false));
        QCOMPARE(reopened.source(),QString("# Hi!"));
        v.input(":q<CR>");
        QTRY_COMPARE(quit.size(),1);
    }
    void foreignBuffer() {
        VimSession v;
        v.start();
        v.setContext("Mine",true);
        v.input(":enew!<CR>iOther<Esc>");
        v.flush();
        QCOMPARE(v.text(),QString("Mine"));
    }
    void crashDuringEdit() {
        VimSession v;
        v.start();
        v.setContext("Hello",false);
        v.input("A!<Esc>");
        QVERIFY(v.flush());
        v.input(":cq!<CR>");
        QSignalSpy errors(&v,&VimSession::failed);
        QTRY_COMPARE(errors.size(),1);
        QCOMPARE(v.text(),QString("Hello!"));
    }
};
QTEST_MAIN(VimTests)
#include "vimtests.moc"
