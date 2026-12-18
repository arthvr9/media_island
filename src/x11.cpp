#include "x11.h"

#include <QGuiApplication>
#include <QtGui/qguiapplication_platform.h>

#include <xcb/shape.h>
#include <xcb/xcb.h>

#include <cstdlib>
#include <cstring>
#include <memory>
#include <type_traits>

namespace {

template <typename F, typename Cookie>
auto fetch(F replyFn, xcb_connection_t *c, Cookie cookie)
{
    xcb_generic_error_t *error = nullptr;
    auto *reply = replyFn(c, cookie, &error);
    std::free(error);
    return std::unique_ptr<std::remove_pointer_t<decltype(reply)>, decltype(&std::free)>(reply, &std::free);
}

xcb_atom_t intern(xcb_connection_t *c, const char *name)
{
    const auto reply = fetch(xcb_intern_atom_reply, c, xcb_intern_atom(c, 0, uint16_t(std::strlen(name)), name));
    return reply ? reply->atom : xcb_atom_t(XCB_ATOM_NONE);
}

struct Atoms
{
    xcb_atom_t stacking;
    xcb_atom_t currentDesktop;
    xcb_atom_t desktop;
    xcb_atom_t state;
    xcb_atom_t fullscreen;
    xcb_atom_t hidden;
    xcb_atom_t type;
    xcb_atom_t dock;
    xcb_atom_t compositor;
};

const Atoms &atoms(xcb_connection_t *c)
{
    static const Atoms cache{
        intern(c, "_NET_CLIENT_LIST_STACKING"),
        intern(c, "_NET_CURRENT_DESKTOP"),
        intern(c, "_NET_WM_DESKTOP"),
        intern(c, "_NET_WM_STATE"),
        intern(c, "_NET_WM_STATE_FULLSCREEN"),
        intern(c, "_NET_WM_STATE_HIDDEN"),
        intern(c, "_NET_WM_WINDOW_TYPE"),
        intern(c, "_NET_WM_WINDOW_TYPE_DOCK"),
        intern(c, "_NET_WM_CM_S0"),
    };
    return cache;
}

xcb_get_property_cookie_t request(xcb_connection_t *c, xcb_window_t window, xcb_atom_t property, xcb_atom_t type)
{
    return xcb_get_property(c, 0, window, property, type, 0, 1024);
}

template <typename T>
QList<T> values(xcb_connection_t *c, xcb_get_property_cookie_t cookie)
{
    const auto reply = fetch(xcb_get_property_reply, c, cookie);
    if (!reply)
        return {};

    const auto *data = static_cast<const T *>(xcb_get_property_value(reply.get()));
    return QList<T>(data, data + xcb_get_property_value_length(reply.get()) / int(sizeof(T)));
}

}

namespace x11 {

QList<Client> visibleClients()
{
    auto *native = qApp->nativeInterface<QNativeInterface::QX11Application>();
    if (!native)
        return {};

    xcb_connection_t *c = native->connection();
    const Atoms &a = atoms(c);
    const xcb_window_t root = xcb_setup_roots_iterator(xcb_get_setup(c)).data->root;

    const auto windows = values<xcb_window_t>(c, request(c, root, a.stacking, XCB_ATOM_WINDOW));
    const uint32_t currentDesktop = values<uint32_t>(c, request(c, root, a.currentDesktop, XCB_ATOM_CARDINAL)).value(0);

    struct Pending
    {
        xcb_get_property_cookie_t desktop;
        xcb_get_property_cookie_t state;
        xcb_get_property_cookie_t type;
        xcb_get_geometry_cookie_t geometry;
        xcb_translate_coordinates_cookie_t origin;
    };

    QList<Pending> pending;
    pending.reserve(windows.size());
    for (xcb_window_t window : windows) {
        pending.append({
            request(c, window, a.desktop, XCB_ATOM_CARDINAL),
            request(c, window, a.state, XCB_ATOM_ATOM),
            request(c, window, a.type, XCB_ATOM_ATOM),
            xcb_get_geometry(c, window),
            xcb_translate_coordinates(c, window, root, 0, 0),
        });
    }

    QList<Client> clients;
    for (const Pending &p : pending) {
        const auto desktop = values<uint32_t>(c, p.desktop);
        const auto state = values<xcb_atom_t>(c, p.state);
        const auto type = values<xcb_atom_t>(c, p.type);
        const auto geometry = fetch(xcb_get_geometry_reply, c, p.geometry);
        const auto origin = fetch(xcb_translate_coordinates_reply, c, p.origin);

        if (!geometry || !origin || state.contains(a.hidden))
            continue;
        if (!desktop.isEmpty() && desktop.first() != currentDesktop && desktop.first() != 0xFFFFFFFF)
            continue;

        clients.append({QRect(origin->dst_x, origin->dst_y, geometry->width, geometry->height),
                        type.contains(a.dock), state.contains(a.fullscreen)});
    }
    return clients;
}

bool hasCompositor()
{
    auto *native = qApp->nativeInterface<QNativeInterface::QX11Application>();
    if (!native)
        return false;

    xcb_connection_t *c = native->connection();
    const auto reply = fetch(xcb_get_selection_owner_reply, c, xcb_get_selection_owner(c, atoms(c).compositor));
    return reply && reply->owner != XCB_NONE;
}

void setInputShape(WId window, const QRegion &region)
{
    auto *native = qApp->nativeInterface<QNativeInterface::QX11Application>();
    if (!native)
        return;

    QList<xcb_rectangle_t> rects;
    rects.reserve(region.rectCount());
    for (const QRect &r : region)
        rects.append({int16_t(r.x()), int16_t(r.y()), uint16_t(r.width()), uint16_t(r.height())});

    xcb_connection_t *c = native->connection();
    xcb_shape_rectangles(c, XCB_SHAPE_SO_SET, XCB_SHAPE_SK_INPUT, XCB_CLIP_ORDERING_UNSORTED,
                         xcb_window_t(window), 0, 0, uint32_t(rects.size()), rects.constData());
    xcb_flush(c);
}

void markAsDock(WId window)
{
    auto *native = qApp->nativeInterface<QNativeInterface::QX11Application>();
    if (!native)
        return;

    xcb_connection_t *c = native->connection();
    const Atoms &a = atoms(c);
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, xcb_window_t(window), a.type, XCB_ATOM_ATOM, 32, 1, &a.dock);
    xcb_flush(c);
}

}
