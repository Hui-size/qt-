#include "serverwindow.h"
#include "../common/appearance.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    Appearance::apply(app);
    ServerWindow window;
    window.show();
    return app.exec();
}
