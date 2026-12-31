#include <QtCore>
#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_LINUX)
#include <QWindow>
#include <qpa/qplatformnativeinterface.h>
#include <QApplication>
#endif

#include "hotkeymap.h"
#include "uglobalhotkeys.h"

UGlobalHotkeys::UGlobalHotkeys(QWidget *parent)
    : QWidget(parent)
{
    #if defined(Q_OS_LINUX)
    // Only in an X11 session: under Wayland there is no X11 connection of ours and no way for
    // a program to take a key - nothing is registered there, and nothing is looked at.
    X11Connection = nullptr;
    X11Wid = 0;
    X11KeySymbs = nullptr;
    if (QGuiApplication::platformName().compare("xcb", Qt::CaseInsensitive) == 0) {
        QWindow wndw;
        void* v = qApp->platformNativeInterface()->nativeResourceForWindow("connection", &wndw);
        X11Connection = (xcb_connection_t*)v;
    }
    if (X11Connection) {
        qApp->installNativeEventFilter(this);
        X11Wid = xcb_setup_roots_iterator(xcb_get_setup(X11Connection)).data->root;
        X11KeySymbs = xcb_key_symbols_alloc(X11Connection);
    }
    #endif
    setVisible(false);
}

void UGlobalHotkeys::registerHotkey(const QString& keySeq, size_t id) {
    registerHotkey(UKeySequence(keySeq), id);
}

#if defined(Q_OS_MAC)
OSStatus macHotkeyHandler(EventHandlerCallRef nextHandler, EventRef theEvent, void* userData) {
    Q_UNUSED(nextHandler);
    EventHotKeyID hkCom;
    GetEventParameter(theEvent,kEventParamDirectObject,typeEventHotKeyID,NULL,
        sizeof(hkCom),NULL,&hkCom);
    size_t id = hkCom.id;

    UGlobalHotkeys* caller = (UGlobalHotkeys*)userData;
    caller->onHotkeyPressed(id);
    return noErr;
}
#endif

void UGlobalHotkeys::registerHotkey(const UKeySequence& keySeq, size_t id) {
    if (keySeq.Size() == 0) {
        throw UException("Empty hotkeys");
    }
    #if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
    if (Registered.find(id) != Registered.end()) {
        unregisterHotkey(id);
    }
    #endif
    #if defined(Q_OS_WIN)
    size_t winMod = 0;
    size_t key = VK_F2;

    for (size_t i = 0; i != keySeq.Size(); i++) {
        if (keySeq[i] == Qt::Key_Control) {
            winMod |= MOD_CONTROL;
        } else if (keySeq[i] == Qt::Key_Alt) {
            winMod |= MOD_ALT;
        } else if (keySeq[i] == Qt::Key_Shift) {
            winMod |= MOD_SHIFT;
        } else if (keySeq[i] == Qt::Key_Meta) {
            winMod |= MOD_WIN;
        } else {
            key = QtKeyToWin(keySeq[i]);
        }
    }

    if (key == Qt::Key_Pause)
        key = VK_PAUSE;
    else if (key == Qt::Key_Cancel)
        key = VK_CANCEL;

    if (!RegisterHotKey((HWND)winId(), id, winMod, key)) {
        qDebug() << "Error activating hotkey!";
    } else {
        Registered.insert(id);
    }
    #elif defined(Q_OS_LINUX)
    regLinuxHotkey(keySeq, id);
    #endif
    #if defined(Q_OS_MAC)
    unregisterHotkey(id);

    EventHotKeyRef gMyHotKeyRef;
    EventHotKeyID gMyHotKeyID;
    EventTypeSpec eventType;
    eventType.eventClass=kEventClassKeyboard;
    eventType.eventKind=kEventHotKeyPressed;

    InstallApplicationEventHandler(&macHotkeyHandler, 1, &eventType, this, NULL);

    gMyHotKeyID.signature = uint32_t(id);
    gMyHotKeyID.id=uint32_t(id);

    UKeyData macKey = QtKeyToMac(keySeq);

    RegisterEventHotKey(macKey.key, macKey.mods, gMyHotKeyID,
        GetApplicationEventTarget(), 0, &gMyHotKeyRef);

    HotkeyRefs[id] = gMyHotKeyRef;

    #endif
}

void UGlobalHotkeys::unregisterHotkey(size_t id) {
    #if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
    Q_ASSERT(Registered.find(id) != Registered.end() && "Unregistered hotkey");
    #endif
    #if defined(Q_OS_WIN)
    UnregisterHotKey((HWND)winId(), id);
    #elif defined(Q_OS_LINUX)
    unregLinuxHotkey(id);
    #endif
    #if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
    Registered.remove(id);
    #endif
    #if defined(Q_OS_MAC)
    if (HotkeyRefs.find(id) != HotkeyRefs.end()) {
        UnregisterEventHotKey(HotkeyRefs[id]);
    }
    #endif
}

void UGlobalHotkeys::unregisterAllHotkeys()
{
#ifdef Q_OS_WIN
	QSet<size_t> Temp = Registered;
    for (size_t id : Temp)
        this->unregisterHotkey(id);
#elif defined(Q_OS_LINUX)
    for (size_t id :Registered.keys())
        this->unregisterHotkey(id);
#endif
}

UGlobalHotkeys::~UGlobalHotkeys() {
    #if defined(Q_OS_WIN)
    for (QSet<size_t>::iterator i = Registered.begin(); i != Registered.end(); i++) {
        UnregisterHotKey((HWND)winId(), *i);
    }
    #elif defined(Q_OS_LINUX)
    if (X11KeySymbs)
        xcb_key_symbols_free(X11KeySymbs);
    #endif
}

#if defined(Q_OS_MAC)
void UGlobalHotkeys::onHotkeyPressed(size_t id) {
    emit activated(id);
}
#endif

#if defined(Q_OS_WIN)
bool UGlobalHotkeys::winEvent(MSG * message) {
    if (message->message == WM_HOTKEY) {
        size_t id = message->wParam;
        Q_ASSERT(Registered.find(id) != Registered.end() && "Unregistered hotkey");
        emit activated(id);
    }
    return false;
}

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
bool UGlobalHotkeys::nativeEvent(const QByteArray &eventType,
                                       void *message, qintptr *result)
#else
bool UGlobalHotkeys::nativeEvent(const QByteArray &eventType,
                                       void *message, long *result)
#endif
{
    Q_UNUSED(eventType);
    Q_UNUSED(result);
    return winEvent((MSG*)message);
}

#elif defined(Q_OS_LINUX)

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
bool UGlobalHotkeys::nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result) {
#else
bool UGlobalHotkeys::nativeEventFilter(const QByteArray &eventType, void *message, long *result) {
#endif
    Q_UNUSED(result);
    if (!X11Connection || eventType != "xcb_generic_event_t")
        return false;
    return linuxEvent(static_cast<xcb_generic_event_t*>(message));
}

bool UGlobalHotkeys::linuxEvent(xcb_generic_event_t *message)
{
    if ( (message->response_type & ~0x80) == XCB_KEY_PRESS ) {
        xcb_key_press_event_t *ev = (xcb_key_press_event_t*)message;
        // (what Num Lock and Caps Lock add to the state is no part of a hotkey; the buttons of the pointer neither)
        auto ind = Registered.key( {ev->detail, (ev->state & (XCB_MOD_MASK_SHIFT | XCB_MOD_MASK_CONTROL | XCB_MOD_MASK_1 | XCB_MOD_MASK_4))} );

        if (ind == 0) // this is not hotkeys
            return false;

        emit activated(ind);
        return true;
    }
    return false;
}

void UGlobalHotkeys::regLinuxHotkey(const UKeySequence &keySeq, size_t id)
{
    if (!X11Connection)
        return; // no X11 session: see the constructor
    UHotkeyData data;
    UKeyData keyData = QtKeyToLinux(keySeq);

    xcb_keycode_t *keyC = xcb_key_symbols_get_keycode(X11KeySymbs, keyData.key);
    // a key this keyboard does not have
    if (!keyC || *keyC == XCB_NO_SYMBOL) {
        free(keyC);
        throw UException("Invalid hotkey: this keyboard has no such key");
    }

    data.keyCode = *keyC;
    data.mods = keyData.mods;
    free(keyC);

    // with and without Num Lock and Caps Lock: to X11 each is a key of its own
    for (uint16_t locks : { 0, (int)XCB_MOD_MASK_2, (int)XCB_MOD_MASK_LOCK, (int)(XCB_MOD_MASK_2 | XCB_MOD_MASK_LOCK) })
        xcb_grab_key(X11Connection, 1, X11Wid, data.mods | locks, data.keyCode, XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC);

    Registered.insert(id, data);
}

void UGlobalHotkeys::unregLinuxHotkey(size_t id)
{
    if (!X11Connection) {
        Registered.remove(id);
        return;
    }
    UHotkeyData data = Registered.take(id);
    for (uint16_t locks : { 0, (int)XCB_MOD_MASK_2, (int)XCB_MOD_MASK_LOCK, (int)(XCB_MOD_MASK_2 | XCB_MOD_MASK_LOCK) })
        xcb_ungrab_key(X11Connection, data.keyCode, X11Wid, data.mods | locks);
}
#endif
