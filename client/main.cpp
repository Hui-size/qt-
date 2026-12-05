#include "clientwindow.h"
#include "../common/appearance.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    Appearance::apply(app);
    ClientWindow window;
    window.show();
    return app.exec();
}
