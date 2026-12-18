#pragma once

#include <QList>
#include <QRect>

namespace x11 {

struct Client
{
    QRect rect;
    bool dock = false;
    bool fullscreen = false;
};

// Windows on the current desktop, bottom to top, minimized ones left out.
QList<Client> visibleClients();

}
