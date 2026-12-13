#import <AppKit/AppKit.h>
#include <QQuickWindow>

void matchTitleBar(QQuickWindow *window) {
    auto update = [window](const QColor &color) {
        NSWindow *native = reinterpret_cast<NSView *>(window->winId()).window;
        native.titlebarAppearsTransparent = YES;
        native.titlebarSeparatorStyle = NSTitlebarSeparatorStyleNone;
        native.backgroundColor = [NSColor colorWithSRGBRed:color.redF() green:color.greenF()
                                                      blue:color.blueF() alpha:1];
        native.appearance = [NSAppearance appearanceNamed:color.lightnessF() < 0.5
            ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
    };
    QObject::connect(window, &QQuickWindow::colorChanged, window, update);
    update(window->color());
}
