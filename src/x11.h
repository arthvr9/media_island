#pragma once

#include <QList>
#include <QRect>
#include <QRegion>
#include <QtGui/qwindowdefs.h>

namespace x11 {

struct Client
{
    QRect rect;
    bool dock = false;
    bool fullscreen = false;
};

// Windows on the current desktop, bottom to top, minimized ones left out.
QList<Client> visibleClients();
bool hasCompositor();
void setInputShape(WId window, const QRegion &region);
void markAsDock(WId window);

}
