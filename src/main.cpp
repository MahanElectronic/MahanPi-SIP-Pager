// MahanPi SIP Pager: the nurse call and paging terminal with the 4.3-inch
// screen, for Ubuntu 24.04 on the 6.12 kernel (Allwinner V3s).
//
//   sippager [--config FILE] [--state DIR] [--web DIR] [--fonts DIR] [--no-web]
#include "app.hpp"
#include <QGuiApplication>
#include <csignal>
#include <cstring>
#include <iostream>

#ifndef SIPPAGER_VERSION
#define SIPPAGER_VERSION "2.0.0"
#endif

void registerPlugins();

namespace {
void quitOnSignal(int) { QGuiApplication::quit(); }
}

int main(int argc, char** argv) {
    Paths paths;
    for (int i = 1; i < argc; ++i) {
        const std::string option = argv[i];
        const auto value = [&](std::string& out) {
            if (i + 1 >= argc) { std::cerr << option << " needs a value" << std::endl; std::exit(2); }
            out = argv[++i];
        };
        if (option == "--config") value(paths.config);
        else if (option == "--state") value(paths.state);
        else if (option == "--web") value(paths.web);
        else if (option == "--fonts") value(paths.fonts);
        else if (option == "--no-web") paths.webPanel = false;
        else if (option == "--version") { std::cout << SIPPAGER_VERSION << std::endl; return 0; }
        else { std::cerr << "unknown option " << option << std::endl; return 2; }
    }
    // The screen is /dev/fb0 (the 6.12 kernel's DRM fbdev); the keys are read
    // by keys.cpp, so Qt opens no input device of its own.
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "linuxfb:fb=/dev/fb0");
    qputenv("QT_QPA_FB_DISABLE_INPUT", "1");
    qputenv("QT_QPA_FB_HIDECURSOR", "1");
    registerPlugins();
    QGuiApplication application(argc, argv);
    std::signal(SIGTERM, quitOnSignal);
    std::signal(SIGINT, quitOnSignal);
    App app(paths, SIPPAGER_VERSION);
    if (!app.start()) return 1;
    return application.exec();
}
