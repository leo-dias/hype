#include "vimsession.h"
#include <QDir>
#include <QElapsedTimer>
#include <QStandardPaths>
#include <msgpack.h>

static void pack(msgpack_packer *p, const QVariant &v) {
    switch (v.typeId()) {
    case QMetaType::Bool:
        if (v.toBool())
            msgpack_pack_true(p);
        else
            msgpack_pack_false(p);
        break;
    case QMetaType::Int:
    case QMetaType::LongLong:
        msgpack_pack_int64(p, v.toLongLong());
        break;
    case QMetaType::QVariantList: {
        auto a = v.toList();
        msgpack_pack_array(p, a.size());
        for (auto &item : a)
            pack(p, item);
        break;
    }
    case QMetaType::QVariantMap: {
        auto m = v.toMap();
        msgpack_pack_map(p, m.size());
        for (auto i = m.begin(); i != m.end(); ++i) {
            pack(p, i.key());
            pack(p, i.value());
        }
        break;
    }
    default: {
        auto bytes = v.toString().toUtf8();
        msgpack_pack_str_with_body(p, bytes.data(), bytes.size());
    }
    }
}
static QVariant unpack(const msgpack_object &o) {
    auto &v = o.via;
    switch (o.type) {
    case MSGPACK_OBJECT_BOOLEAN:
        return v.boolean;
    case MSGPACK_OBJECT_POSITIVE_INTEGER:
        return qint64(v.u64);
    case MSGPACK_OBJECT_NEGATIVE_INTEGER:
        return qint64(v.i64);
    case MSGPACK_OBJECT_STR:
        return QString::fromUtf8(v.str.ptr, v.str.size);
    case MSGPACK_OBJECT_ARRAY: {
        QVariantList list;
        for (uint i = 0; i < v.array.size; ++i)
            list.push_back(unpack(v.array.ptr[i]));
        return list;
    }
    case MSGPACK_OBJECT_MAP: {
        QVariantMap map;
        for (uint i = 0; i < v.map.size; ++i)
            map.insert(unpack(v.map.ptr[i].key).toString(), unpack(v.map.ptr[i].val));
        return map;
    }
    default:
        return {};
    }
}
void VimSession::send(QString method, QVariantList args) {
    if (!running)
        return;
    msgpack_sbuffer buffer;
    msgpack_sbuffer_init(&buffer);
    msgpack_packer p;
    msgpack_packer_init(&p, &buffer, msgpack_sbuffer_write);
    pack(&p, QVariantList{2, method, args});
    process.write(buffer.data, buffer.size);
    msgpack_sbuffer_destroy(&buffer);
}
void VimSession::lua(QString code, QVariantList args) { send("nvim_exec_lua", {code, args}); }
void VimSession::input(QString keys) {
    if (!initialized || acknowledged < inputBarrier) {
        if (running)
            queued.append(keys);
        return;
    }
    // Only fast input can finish a pending text object such as vi{motion}.
    send("nvim_input", {keys});
    if (generation)
        lua("Hype.acknowledge(...)", {++serial});
}
void VimSession::drainKeys() {
    if (acknowledged < inputBarrier) return;
    for (const auto &key : queued) input(key);
    queued.clear();
}
// Fast input must not overtake the non-fast RPCs that change its destination.
void VimSession::loadBuffer() {
    inputBarrier = ++serial;
    lua("Hype.load(...)", {generation, current, position, serial});
}
void VimSession::replace(QString text) {
    inputBarrier = ++serial;
    lua("Hype.replace(...)", {generation, text, serial});
}
void VimSession::paste(QString text) {
    inputBarrier = ++serial;
    lua("Hype.paste(...)", {generation, text, serial});
}
void VimSession::moveCursor(int offset) {
    position = offset;
    if (initialized) {
        inputBarrier = ++serial;
        lua("Hype.move(...)", {generation, offset, serial});
    }
}
void VimSession::setContext(QString text, bool markdown, int pos) {
    ++generation;
    current = text;
    source = markdown;
    position = pos;
    if (initialized)
        loadBuffer();
}
bool VimSession::flush() {
    QElapsedTimer clock;
    clock.start();
    while (running && (!initialized || acknowledged < serial)) {
        const int left = 1500 - int(clock.elapsed());
        if (left <= 0) {
            fail("Neovim did not respond. Check the last edit before continuing.");
            return false;
        }
        process.waitForReadyRead(left);
    }
    if (running)
        emit flushed();
    return running;
}
void VimSession::receive(QByteArray data) {
    pending.append(data);
    while (!pending.isEmpty()) {
        msgpack_unpacked result;
        msgpack_unpacked_init(&result);
        size_t used = 0;
        auto status = msgpack_unpack_next(&result, pending.constData(), pending.size(), &used);
        auto packet = status > 0 ? unpack(result.data).toList() : QVariantList{};
        msgpack_unpacked_destroy(&result);
        if (status == MSGPACK_UNPACK_CONTINUE && pending.size() < 64000000)
            return;
        if (status <= 0 || packet.size() != 3 || packet[0].toInt() != 2) {
            fail("Invalid Neovim response");
            return;
        }
        pending.remove(0, used);
        auto name = packet[1].toString();
        auto args = packet[2].toList();
        if (name == "redraw")
            emit redraw(args);
        else if (name == "hype_ready") {
            timeout.stop();
            initialized = true;
            if (generation)
                loadBuffer();
            drainKeys();
            emit ready();
        } else if (name == "config_error") {
            stop();
            emit warning(args.value(0).toString());
            launch(true);
            return;
        } else if (name == "sync") {
            acknowledged = qMax(acknowledged, args.value(1).toInt());
            if (args.value(0).toInt() != generation)
                continue;
            ranges = args.value(4).toList();
            if (args.value(2).typeId() == QMetaType::QString && current != args[2].toString()) {
                current = args[2].toString();
                emit edited(current, source);
            }
            emit cursor(args.value(3).toInt());
            drainKeys();
        } else if (name == "save" && args.value(0).toInt() == generation)
            emit saveRequested();
        else if (name == "quit")
            emit quitRequested();
        else if (name == "foreign")
            fail("Only the Hype buffer can be edited here.");
        else if (name == "nvim_error_event")
            emit warning(args.value(1).toString());
        else
            emit message(name, args);
    }
}
VimSession::VimSession() {
    timeout.setSingleShot(true);
    connect(&timeout, &QTimer::timeout, this, [this] { fail("Neovim startup timed out"); });
    connect(&process, &QProcess::readyReadStandardOutput, this, [this] {
        auto data = process.readAllStandardOutput();
        if (running)
            receive(data);
    });
    connect(&process, &QProcess::finished, this, [this] {
        if (running)
            fail("Neovim exited unexpectedly");
    });
    connect(&process, &QProcess::errorOccurred, this, [this](auto error) {
        if (running && error == QProcess::FailedToStart)
            fail(process.errorString());
    });
}
void VimSession::start() {
    stop();
    queued.clear();
    generation = 0;
    launch(false);
}
void VimSession::launch(bool clean) {
    auto binary = QStandardPaths::findExecutable("nvim");
    if (binary.isEmpty() || !state.isValid()) {
        emit failed("Cannot start Neovim. Check your installation and temporary directory.");
        return;
    }
    auto env = QProcessEnvironment::systemEnvironment();
    for (const auto &key : env.keys())
        if (key.startsWith("VIM") || key.startsWith("NVIM") || key.startsWith("LUA_") ||
            key == "EXINIT")
            env.remove(key);
    for (auto key : {"CONFIG", "CACHE", "DATA", "STATE"})
        env.insert(QString("XDG_%1_HOME").arg(key), state.filePath(key));
    env.insert("NVIM_APPNAME", "hype");
    process.setProcessEnvironment(env);
    process.setWorkingDirectory(state.path());
    process.setStandardErrorFile(QProcess::nullDevice());
    running = true;
    timeout.start(5000);
    process.start(binary, {"--embed", "--clean", "-n", "-i", "NONE"});
    send("nvim_ui_attach", {80, 12, QVariantMap{{"rgb", true}, {"ext_linegrid", true}}});
    QFile init(":/hype-nvim.lua");
    if (!init.open(QFile::ReadOnly))
        return fail(init.errorString());
    lua(QString::fromUtf8(init.readAll()),
        {clean ? QString() : QDir::homePath() + "/.config/hype/nvim/init.lua"});
}
void VimSession::fail(QString error) {
    stop();
    emit failed(error);
}
void VimSession::stop() {
    timeout.stop();
    running = false;
    initialized = false;
    acknowledged = serial;
    pending.clear();
    if (process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished(1000);
    }
}
