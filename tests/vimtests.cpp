#include "apptheme.h"
#include "deck.h"
#include "renderer.h"
#include "vimgrid.h"
#include <QClipboard>
#include "vimsession.h"
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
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
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, home.path());
        QQuickStyle::setStyle("Basic");
        qmlRegisterType<SlideItem>("Hype", 1, 0, "SlideCanvas");
        qmlRegisterType<AppTheme>("Hype", 1, 0, "AppTheme");
        config = home.filePath(".config/hype/nvim/init.lua");
        write(home.filePath(".config/nvim/init.lua"), "error('personal init loaded')");
        qputenv("VIMINIT", "lua error('personal init loaded')");
    }
    void cleanup() { QFile::remove(config); }
    void cleanStartup() {
        VimSession v;
        QSignalSpy errors(&v, &VimSession::failed), ready(&v, &VimSession::ready),
            grid(&v, &VimSession::redraw);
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
        QTRY_VERIFY(
            std::any_of(messages.begin(), messages.end(), [](auto m) { return m[0] == "mapped"; }));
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
        connect(&v, &VimSession::edited, this, [&](QString t, bool) { text = t; });
        v.start();
        v.setContext("", false);
        v.input("iα😀");
        QVERIFY(v.flush());
        QCOMPARE(text, QString("α😀"));
        v.setContext("Two", false);
        v.input("A!<Esc>");
        QVERIFY(v.flush());
        QCOMPARE(text, QString("Two!"));
        v.setContext("Two", false);
        v.input("u");
        QVERIFY(v.flush());
        QCOMPARE(v.text(), QString("Two"));
    }
    void saveReopen() {
        Deck deck;
        VimSession v;
        QString path = home.filePath("deck.md");
        connect(&v, &VimSession::edited, &deck, &Deck::editSource);
        connect(&v, &VimSession::saveRequested, this, [&] { QVERIFY(deck.savePath(path)); });
        QSignalSpy quit(&v, &VimSession::quitRequested);
        v.start();
        v.setContext("# Hi", true);
        v.input("A!<Esc>:w<CR>");
        QTRY_VERIFY(QFile::exists(path));
        Deck reopened;
        QVERIFY(reopened.loadPath(path, false));
        QCOMPARE(reopened.source(), QString("# Hi!"));
        v.input(":q<CR>");
        QTRY_COMPARE(quit.size(), 1);
    }
    void foreignBuffer() {
        VimSession v;
        v.start();
        v.setContext("Mine", true);
        v.input(":enew!<CR>iOther<Esc>");
        v.flush();
        QCOMPARE(v.text(), QString("Mine"));
    }
    void crashDuringEdit() {
        VimSession v;
        v.start();
        v.setContext("Hello", false);
        v.input("A!<Esc>");
        QVERIFY(v.flush());
        v.input(":cq!<CR>");
        QSignalSpy errors(&v, &VimSession::failed);
        QTRY_COMPARE(errors.size(), 1);
        QCOMPARE(v.text(), QString("Hello!"));
    }
    void visualInnerWord() {
        VimSession v;
        v.start();
        v.setContext("one two", false, 1);
        QVERIFY(v.flush());
        for (auto key : {"v", "i", "w"}) {
            v.input(key);
            QTest::qWait(60);
        }
        QVERIFY(v.flush());
        QCOMPARE(v.selection().size(), 1);
        QCOMPARE(v.selection().first().toList(), QVariantList({0, 3}));
        v.input("cnew<Esc>");
        QVERIFY(v.flush());
        QCOMPARE(v.text(), QString("new two"));
    }
    void vimEditing() {
        VimSession v;
        v.start();
        v.setContext("one two", false);
        v.input("d");
        QTest::qWait(40);
        v.input("w");
        QVERIFY(v.flush());
        QCOMPARE(v.text(), QString("two"));
        v.input("u");
        QVERIFY(v.flush());
        QCOMPARE(v.text(), QString("one two"));
        v.input("<C-r>");
        QVERIFY(v.flush());
        QCOMPARE(v.text(), QString("two"));
        v.input("qaA!<Esc>q@a");
        QVERIFY(v.flush());
        QCOMPARE(v.text(), QString("two!!"));
        v.input(":%s/two/three/g<CR>");
        QVERIFY(v.flush());
        QCOMPARE(v.text(), QString("three!!"));
        v.input("/ree<CR>");
        QVERIFY(v.flush());
        QCOMPARE(v.selection().first().toList().first().toInt(), 2);
        v.setContext("abc\ndef", true);
        v.input("<C-v>jl");
        QVERIFY(v.flush());
        QCOMPARE(v.selection().size(), 2);
    }
    void settingsRoundTrip() {
        {
            VimGrid g;
            QVERIFY(!g.enabledForEditing());
            g.setPreference(true);
        }
        {
            VimGrid g;
            QVERIFY(g.enabledForEditing());
            g.leave();
            QVERIFY(!g.enabledForEditing());
        }
        {
            VimGrid g;
            QVERIFY(g.enabledForEditing());
            g.setPreference(false);
        }
        VimGrid g;
        QVERIFY(!g.enabledForEditing());
    }
    void transitions_data() {
        QTest::addColumn<QString>("action");
        for (auto name : {"wheel", "paste", "navigate", "sidebar", "presentation"})
            QTest::newRow(name) << QString(name);
    }
    void transitions() {
        QFETCH(QString, action);
        Deck deck;
        deck.editSource("One\n\n---\n\nTwo\n");
        VimGrid g;
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("deck", &deck);
        engine.rootContext()->setContextProperty("vimGrid", &g);
        engine.addImageProvider("slides", new Thumbnails(&deck));
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().empty());
        auto w = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        w->requestActivate();
        QTRY_VERIFY(w->isActive());
        g.setPreference(true);
        auto cleanup = qScopeGuard([&] { g.setPreference(false); });
        w->findChild<QQuickItem *>("slideEditor")->forceActiveFocus();
        QVERIFY(g.flush());
        if (action == "presentation") {
            QTest::keyClick(w, Qt::Key_P, Qt::ControlModifier);
            QTRY_VERIFY(w->property("presenting").toBool());
            for (auto key : {Qt::Key_J, Qt::Key_K, Qt::Key_L, Qt::Key_H}) {
                QTest::keyClick(w, key);
                QCOMPARE(deck.selected(), key == Qt::Key_J || key == Qt::Key_L ? 1 : 0);
            }
            QTest::keyClick(w, Qt::Key_Escape);
            QTRY_VERIFY(!w->property("presenting").toBool());
            g.setPreference(false);
            QTest::keyClick(w, Qt::Key_P, Qt::ControlModifier);
            QTRY_VERIFY(w->property("presenting").toBool());
            QTest::keyClick(w, Qt::Key_J);
            QTest::keyClick(w, Qt::Key_L);
            QCOMPARE(deck.selected(), 0);
            QTest::keyClick(w, Qt::Key_Right);
            QCOMPARE(deck.selected(), 1);
            QTest::keyClick(w, Qt::Key_K);
            QTest::keyClick(w, Qt::Key_H);
            QCOMPARE(deck.selected(), 1);
            QTest::keyClick(w, Qt::Key_Escape);
            return;
        }
        if (action == "sidebar") {
            QTest::keyClick(w, Qt::Key_Tab);
            auto sidebar = w->findChild<QQuickItem *>("thumbnails");
            QTRY_VERIFY(sidebar->hasActiveFocus());
            QTest::keyClick(w, Qt::Key_J);
            QCOMPARE(deck.selected(), 1);
            QTest::keyClick(w, Qt::Key_J);
            QCOMPARE(deck.selected(), 1);
            QTest::keyClick(w, Qt::Key_K);
            QCOMPARE(deck.selected(), 0);
            QTest::keyClick(w, Qt::Key_Tab);
            for (auto key : {Qt::Key_0, Qt::Key_I, Qt::Key_J, Qt::Key_K, Qt::Key_Escape})
                QTest::keyClick(w, key);
            QVERIFY(g.flush());
            QCOMPARE(deck.slideText(), QString("jkOne"));
            g.setPreference(false);
            sidebar->forceActiveFocus();
            QTest::keyClick(w, Qt::Key_J);
            QCOMPARE(deck.selected(), 0);
            return;
        }
        if (action == "navigate") {
            QTest::keyClick(w, Qt::Key_Period, Qt::ControlModifier);
            QTRY_VERIFY(w->findChild<QQuickItem *>("sourceEditor")->hasActiveFocus());
            QTest::keyClick(w, Qt::Key_Down, Qt::ControlModifier);
            QCOMPARE(deck.selected(), 1);
        }
        QTest::keyClick(w, Qt::Key_0);
        QTest::keyClick(w, Qt::Key_I);
        if (action == "paste") {
            QGuiApplication::clipboard()->setText("PASTE");
            QTest::keyClick(w, Qt::Key_V, Qt::ControlModifier);
            QVERIFY(g.flush());
            QCOMPARE(deck.slideText(), QString("PASTEOne"));
        } else if (action == "wheel") {
            QTest::keyClick(w, Qt::Key_X);
            auto p = w->findChild<QQuickItem *>("thumbnails")->mapToScene({30, 40});
            QWheelEvent wheel(p, w->mapToGlobal(p.toPoint()), {}, {0, -120}, Qt::NoButton,
                              Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(w, &wheel);
            QCOMPARE(deck.selected(), 1);
            QVERIFY(deck.source().startsWith("xOne"));
        } else {
            QTest::keyClick(w, Qt::Key_X);
            QVERIFY(g.flush());
            QVERIFY2(deck.source().contains("xTwo"), qPrintable(deck.source()));
        }
    }
    void focusAndCommands() {
        Deck deck;
        deck.editSource("😀 abc\n");
        VimGrid g;
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("deck", &deck);
        engine.rootContext()->setContextProperty("vimGrid", &g);
        engine.addImageProvider("slides", new Thumbnails(&deck));
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().empty());
        auto w = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        auto slide = w->findChild<QQuickItem *>("slideEditor");
        auto source = w->findChild<QQuickItem *>("sourceEditor");
        auto toggle = w->findChild<QObject *>("useVim");
        QVERIFY(slide && source && toggle);
        w->requestActivate();
        QTRY_VERIFY(w->isActive());
        QVERIFY(QMetaObject::invokeMethod(toggle, "click"));
        QTRY_VERIFY(g.enabledForEditing());
        slide->forceActiveFocus();
        QTRY_VERIFY(g.isVisible() && g.width() > 100);
        QTest::mouseClick(w, Qt::LeftButton, {}, g.mapToScene({12, 10}).toPoint());
        QTRY_VERIFY(slide->hasActiveFocus());
        for (auto key : {Qt::Key_Escape, Qt::Key_I, Qt::Key_V, Qt::Key_Slash}) {
            QTest::keyClick(w, key);
            QTest::keyClick(w, Qt::Key_Tab);
            QTRY_VERIFY(!slide->hasActiveFocus());
            QTest::keyClick(w, Qt::Key_Backtab, Qt::ShiftModifier);
            QTRY_VERIFY(slide->hasActiveFocus());
            QTest::keyClick(w, Qt::Key_Escape);
        }
        for (auto key : {Qt::Key_0, Qt::Key_W, Qt::Key_V, Qt::Key_E})
            QTest::keyClick(w, key);
        QTest::keyClick(w, Qt::Key_B, Qt::ControlModifier);
        QTRY_COMPARE(deck.slideText(), QString("😀 **abc**"));
        QTest::keyClick(w, Qt::Key_U);
        QTRY_COMPARE(deck.slideText(), QString("😀 abc"));
        for (auto key : {Qt::Key_0, Qt::Key_W, Qt::Key_V, Qt::Key_I, Qt::Key_W})
            QTest::keyClick(w, key, Qt::NoModifier, 40);
        QTest::keyClick(w, Qt::Key_B, Qt::ControlModifier);
        QTRY_COMPARE(deck.slideText(), QString("😀 **abc**"));
        QVERIFY(g.enabledForEditing());
        QTest::keyClick(w, Qt::Key_U);
        QTRY_COMPARE(deck.slideText(), QString("😀 abc"));
        QTest::keyClick(w, Qt::Key_Period, Qt::ControlModifier);
        QTRY_VERIFY(source->hasActiveFocus());
        QTest::keyClick(w, Qt::Key_Dollar);
        QTest::keyClick(w, Qt::Key_A);
        QTest::keyClick(w, Qt::Key_X);
        QTest::keyClick(w, Qt::Key_Escape);
        QTRY_VERIFY(deck.source().contains("abcx"));
        QTest::keyClick(w, Qt::Key_U);
        QTRY_VERIFY(!deck.source().contains("abcx"));
        QTest::keyClick(w, Qt::Key_R, Qt::MetaModifier);
        QTRY_VERIFY(deck.source().contains("abcx"));
        QTest::keyClick(w, Qt::Key_P, Qt::ControlModifier);
        QTRY_VERIFY(w->property("presenting").toBool());
        QTest::keyClick(w, Qt::Key_Escape);
        QTRY_VERIFY(!w->property("presenting").toBool());
        g.setPreference(false);
    }
};
QTEST_MAIN(VimTests)
#include "vimtests.moc"
