#include "base/libvirtservice.h"
#include "ui/wizard/createwizard.h"

#include <QApplication>
#include <QTimer>

#include <cstdio>

int main(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    LibvirtService service;
    CreateWizard wizard(&service, {QStringLiteral("existing-vm")});
    wizard.show();

    QTimer::singleShot(150, &app, &QCoreApplication::quit);
    const int rc = app.exec();
    std::printf("%s: createwizard smoke\n", rc == 0 ? "PASS" : "FAIL");
    return rc;
}
