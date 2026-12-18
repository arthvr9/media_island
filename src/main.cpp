#include "island.h"
#include "mpris.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("media-island"));
    app.setApplicationName(QStringLiteral("media-island"));

    Mpris mpris;
    Island island(&mpris);

    return app.exec();
}
