// The board's Qt is static (Qt 5.15.16, os-image/build-mahanpi.sh of
// IoTCPlusPlus): its platform plugin is linked in and imported here. The
// PC's Qt is shared and finds its plugins itself (STATIC_QT unset).
#ifdef STATIC_QT
#include <QtPlugin>
Q_IMPORT_PLUGIN(QLinuxFbIntegrationPlugin)
#endif
void registerPlugins() {}
