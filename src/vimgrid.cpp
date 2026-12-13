#include "vimgrid.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QPainter>
#include <QQuickWindow>

VimGrid::VimGrid() {
    setVisible(false);
    setAcceptedMouseButtons(Qt::LeftButton);
    setZ(10);
    font.setFamily("Menlo");
    font.setPixelSize(16);
    QFontMetrics metrics(font);
    cw = metrics.horizontalAdvance('M');
    ch = metrics.height() + 2;
    connect(&session, &VimSession::ready, this, &VimGrid::resizeGrid);
    connect(&session, &VimSession::redraw, this, &VimGrid::redraw);
    connect(&session, &VimSession::warning, this, &VimGrid::notice);
    connect(&session, &VimSession::failed, this, [this](QString reason) {
        leave();
        emit notice(reason);
    });
    connect(&session, &VimSession::quitRequested, this, &VimGrid::leave);
    connect(&session, &VimSession::saveRequested, this, &VimGrid::saveRequested);
    connect(&session, &VimSession::cursor, this, &VimGrid::cursor);
    connect(&session, &VimSession::edited, this, [this](QString text, bool markdown) {
        original = text;
        emit textChanged();
        emit edited(text, markdown);
    });
    if (settings.value("editor/useVim", false).toBool())
        enable();
}
void VimGrid::enable() {
    active = true;
    selected = -1;
    rows.clear();
    styles.clear();
    qApp->installEventFilter(this);
    session.start();
    emit preferenceChanged();
}
void VimGrid::leave() {
    qApp->removeEventFilter(this);
    active = false;
    setVisible(false);
    session.stop();
    emit preferenceChanged();
}
void VimGrid::setPreference(bool value) {
    if (active && !flush())
        return;
    settings.setValue("editor/useVim", value);
    settings.sync();
    if (value != active)
        value ? enable() : leave();
}
void VimGrid::context(QString text, bool markdown, int index, int position, bool force) {
    if (!active)
        return;
    if (!force && source == markdown && original == text && (markdown || selected == index)) {
        if (selected != index) {
            selected = index;
            session.moveCursor(position);
        }
        return;
    }
    original = text;
    source = markdown;
    selected = index;
    session.setContext(text, markdown, position);
}
void VimGrid::attach(QQuickItem *frame, QQuickItem *target) {
    if (parentItem()) {
        disconnect(parentItem(), &QQuickItem::widthChanged, this, &VimGrid::resizeGrid);
        disconnect(parentItem(), &QQuickItem::heightChanged, this, &VimGrid::resizeGrid);
        if (editor)
            disconnect(editor, &QQuickItem::activeFocusChanged, this, nullptr);
    }
    setParentItem(frame);
    editor = target;
    connect(editor, &QQuickItem::activeFocusChanged, this, [this] { update(); });
    connect(frame, &QQuickItem::widthChanged, this, &VimGrid::resizeGrid);
    connect(frame, &QQuickItem::heightChanged, this, &VimGrid::resizeGrid);
    setVisible(active);
    resizeGrid();
}
void VimGrid::resizeGrid() {
    if (!parentItem() || !active)
        return;
    setPosition({1, 1});
    setSize(QSizeF(qMax(0., parentItem()->width() - 2), qMax(0., parentItem()->height() - 2)));
    session.send("nvim_ui_try_resize", {qBound(12, int((width() - 16) / cw), 1000),
                                        qBound(3, int((height() - 6) / ch), 500)});
}
void VimGrid::redraw(QVariantList events) {
    for (auto &e : events) {
        auto batch = e.toList();
        if (batch.isEmpty())
            continue;
        auto event = batch.takeFirst().toString();
        for (auto &entry : batch) {
            auto args = entry.toList();
            auto n = [&](int i) { return args.value(i).toInt(); };
            if (event == "hl_attr_define")
                styles.insert(n(0), args.value(1).toMap());
            if (event == "mode_change")
                mode = args.value(0).toString();
            if (n(0) != 1)
                continue;
            if (event == "grid_resize")
                rows = QVector<QVector<Cell>>(qBound(1, n(2), 500),
                                              QVector<Cell>(qBound(1, n(1), 1000)));
            if (event == "grid_clear")
                for (auto &row : rows)
                    row.fill({});
            if (event == "grid_cursor_goto")
                caret = {n(2), n(1)};
            if (event == "grid_line" && n(1) >= 0 && n(1) < rows.size()) {
                auto &row = rows[n(1)];
                int x = n(2), hl = 0;
                for (auto &val : args.value(3).toList()) {
                    auto cell = val.toList();
                    if (cell.size() > 1)
                        hl = cell[1].toInt();
                    int repeat = cell.value(2, 1).toInt();
                    while (repeat-- > 0 && x >= 0 && x < row.size())
                        row[x++] = {cell.value(0).toString(), hl};
                }
            }
            if (event == "grid_scroll") {
                auto old = rows;
                for (int y = qMax(0, n(1)); y < qMin(n(2), int(rows.size())); ++y)
                    for (int x = qMax(0, n(3)); x < qMin(n(4), int(rows[y].size())); ++x)
                        rows[y][x] = old.value(y + n(5)).value(x + n(6));
            }
        }
    }
    update();
}
void VimGrid::paint(QPainter *p) {
    if (!editor)
        return;
    auto bg = parentItem()->property("color").value<QColor>();
    auto fg = editor->property("color").value<QColor>();
    p->fillRect(boundingRect(), bg);
    p->setFont(font);
    for (int y = 0; y < rows.size(); ++y)
        for (int x = 0; x < rows[y].size(); ++x) {
            const auto &cell = rows[y][x];
            auto hl = styles.value(cell.highlight);
            auto ink = hl.contains("foreground") ? QColor::fromRgb(hl["foreground"].toUInt()) : fg;
            auto paper =
                hl.contains("background") ? QColor::fromRgb(hl["background"].toUInt()) : bg;
            bool cursor = caret == QPoint(x, y) && editor->hasActiveFocus();
            // A dark Neovim colorscheme can otherwise draw pale text on a light slide theme.
            if (qAbs(ink.lightnessF() - paper.lightnessF()) < .32)
                ink = paper.lightnessF() > .5 ? QColor(Qt::black) : QColor(Qt::white);
            if (hl.value("reverse").toBool())
                std::swap(ink, paper);
            if (cursor && mode != "insert") {
                paper = fg;
                ink = bg;
            }
            QRect rect(8 + x * cw, 3 + y * ch, cw, ch);
            if (paper != bg)
                p->fillRect(rect, paper);
            if (cursor && mode == "insert")
                p->fillRect(rect.left(), rect.top(), 2, ch, fg);
            if (!cell.text.isEmpty() && cell.text != " ") {
                p->setPen(ink);
                p->drawText(rect.left(), rect.top() + p->fontMetrics().ascent() + 1, cell.text);
            }
        }
    if (!mode.isEmpty() && !mode.startsWith("cmdline") && !rows.isEmpty() &&
        std::none_of(rows.last().cbegin(), rows.last().cend(),
                     [](auto &cell) { return !cell.text.trimmed().isEmpty(); })) {
        p->setPen(fg);
        p->drawText(boundingRect().adjusted(0, 0, -8, -3), Qt::AlignRight | Qt::AlignBottom,
                    mode.toUpper());
    }
}
static QString keyName(QKeyEvent *e) {
    const bool ctrl =
        e->modifiers() & Qt::MetaModifier; // Qt maps physical Control to Meta on macOS.
    QString name;
    switch (e->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        name = "CR";
        break;
    case Qt::Key_Escape:
        name = "Esc";
        break;
    case Qt::Key_Backspace:
        name = "BS";
        break;
    case Qt::Key_Delete:
        name = "Del";
        break;
    case Qt::Key_Left:
        name = "Left";
        break;
    case Qt::Key_Right:
        name = "Right";
        break;
    case Qt::Key_Down:
        name = "Down";
        break;
    case Qt::Key_Up:
        name = "Up";
        break;
    case Qt::Key_Home:
        name = "Home";
        break;
    case Qt::Key_End:
        name = "End";
        break;
    case Qt::Key_PageDown:
        name = "PageDown";
        break;
    case Qt::Key_PageUp:
        name = "PageUp";
        break;
    default:
        if (ctrl && e->key() >= 32 && e->key() < 127)
            name = QChar(e->key()).toLower();
        else
            return e->text().replace("<", "<lt>");
    }
    return "<" +
           QString(ctrl                                   ? "C-"
                   : (e->modifiers() & Qt::ShiftModifier) ? "S-"
                                                          : "") +
           name + ">";
}
bool VimGrid::eventFilter(QObject *obj, QEvent *event) {
    if (!active || !window() || obj != window())
        return false;
    auto type = event->type();
    if (type == QEvent::MouseButtonPress || type == QEvent::Close || type == QEvent::Shortcut)
        return !flush();
    if (!editor || !editor->hasActiveFocus() || !isVisible())
        return false;
    if (type == QEvent::InputMethod) {
        auto commit = static_cast<QInputMethodEvent *>(event)->commitString();
        if (!commit.isEmpty())
            session.input(commit.replace("<", "<lt>"));
        return true;
    }
    if (type != QEvent::KeyPress && type != QEvent::ShortcutOverride)
        return false;
    auto key = static_cast<QKeyEvent *>(event);
    if (key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab || key->key() == Qt::Key_F5 ||
        key->modifiers() & Qt::ControlModifier) {
        if (!flush())
            return true;
        if (type == QEvent::KeyPress && key->matches(QKeySequence::Paste)) {
            emit pasteRequested();
            return true;
        }
        if (type == QEvent::KeyPress && key->key() == Qt::Key_Z &&
            key->modifiers() & Qt::ControlModifier) {
            emit historyRequested(key->modifiers().testFlag(Qt::ShiftModifier));
            return true;
        }
        return false;
    }
    event->accept();
    if (type == QEvent::KeyPress) {
        auto keys = keyName(key);
        if (!keys.isEmpty())
            session.input(keys);
    }
    return true;
}
void VimGrid::paste() {
    auto text = QGuiApplication::clipboard()->text();
    if (!text.isEmpty())
        session.paste(text);
}
void VimGrid::mouse(QString button, QString action, QPointF point) {
    if (!editor)
        return;
    editor->forceActiveFocus();
    session.send("nvim_input_mouse", {button, action, "", 0, qMax(0, int((point.y() - 3) / ch)),
                                      qMax(0, int((point.x() - 8) / cw))});
}
void VimGrid::mousePressEvent(QMouseEvent *e) { mouse("left", "press", e->position()); }
void VimGrid::mouseMoveEvent(QMouseEvent *e) { mouse("left", "drag", e->position()); }
void VimGrid::mouseReleaseEvent(QMouseEvent *e) { mouse("left", "release", e->position()); }
void VimGrid::wheelEvent(QWheelEvent *e) {
    mouse("wheel", e->angleDelta().y() > 0 ? "up" : "down", e->position());
}
