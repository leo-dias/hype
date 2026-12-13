#pragma once
#include "vimsession.h"
#include <QPointer>
#include <QQuickPaintedItem>
#include <QSettings>

class VimGrid : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(bool enabledForEditing READ enabledForEditing NOTIFY preferenceChanged)
    Q_PROPERTY(QString text READ text NOTIFY textChanged)
    Q_PROPERTY(QVariantList ranges READ ranges NOTIFY textChanged)
  public:
    VimGrid();
    bool enabledForEditing() const { return active; }
    QString text() const { return session.text(); }
    QVariantList ranges() const { return session.selection(); }
    Q_INVOKABLE void setPreference(bool enabled);
    Q_INVOKABLE void leave();
    Q_INVOKABLE void context(QString text, bool markdown, int selected, int position, bool force);
    Q_INVOKABLE void attach(QQuickItem *frame, QQuickItem *editor);
    Q_INVOKABLE bool flush() { return !active || session.flush(); }
    Q_INVOKABLE void replace(QString value) { session.replace(value); }
    Q_INVOKABLE void paste();
    Q_INVOKABLE void moveCursor(int position) { session.moveCursor(position); }
    void paint(QPainter *p) override;
  signals:
    void preferenceChanged();
    void textChanged();
    void notice(QString reason);
    void edited(QString text, bool source);
    void cursor(int position);
    void saveRequested();
    void pasteRequested();
    void historyRequested(bool redo);

  private:
    bool eventFilter(QObject *, QEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void mouse(QString button, QString action, QPointF point);
    void resizeGrid();
    void redraw(QVariantList events);
    void enable();
    VimSession session;
    QSettings settings{QSettings::IniFormat, QSettings::UserScope, "hype", "hype"};
    QPointer<QQuickItem> editor;
    bool active = false, source = false;
    int selected = -1;
    QString original;
    struct Cell {
        QString text;
        int highlight = 0;
    };
    QVector<QVector<Cell>> rows;
    QHash<int, QVariantMap> styles;
    QPoint caret;
    QFont font;
    int cw = 10, ch = 20;
    QString mode;
};
