# MahanPi SIP Pager.
#
# On a PC (Ubuntu 24.04; Qt 5.15, liblinphone 5.2, libevent and OpenSSL from
# apt): the program, the tests and the screen previews.
#   make            build/host/sippager
#   make test       the logic tests (no Qt, no linphone)
#   make preview    PNG pictures of every screen in build/preview/
#
# For the board (Ubuntu 24.04 armhf), with the static Qt 5.15.16 and the
# sysroot that IoTCPlusPlus os-image/build-mahanpi.sh makes:
#   make CROSS=1 [QT_DIR=/opt/qt5.15-armhf-static] [SYSROOT=/opt/mahanpi-armhf-sysroot]
#   -> build/arm/sippager (stripped)

VERSION ?= 2.0.0
CROSS ?=
PKG_CONFIG ?= pkg-config
SOURCES = src/app.cpp src/auth.cpp src/call_log.cpp src/config.cpp src/gpio_out.cpp src/keys.cpp src/main.cpp src/mqtt.cpp src/plugins.cpp \
          src/screen_model.cpp src/sip_phone.cpp src/sip_rules.cpp src/system.cpp src/texts.cpp \
          src/web_server.cpp src/ui/views.cpp
WARNINGS = -Wall -Wextra -Wno-deprecated-declarations
DEFINES = -DSIPPAGER_VERSION=\"$(VERSION)\"

ifeq ($(CROSS),1)
CXX = arm-linux-gnueabihf-g++
STRIP = arm-linux-gnueabihf-strip
QT_DIR ?= /opt/qt5.15-armhf-static
SYSROOT ?= /opt/mahanpi-armhf-sysroot
OUT = build/arm
MULTIARCH = arm-linux-gnueabihf
PKG = PKG_CONFIG_SYSROOT_DIR=$(SYSROOT) PKG_CONFIG_PATH= \
      PKG_CONFIG_LIBDIR=$(SYSROOT)/usr/lib/$(MULTIARCH)/pkgconfig:$(SYSROOT)/usr/share/pkgconfig $(PKG_CONFIG)
# The V3s: Cortex-A7 with NEON and VFPv4, hard float.
CPU = -mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard
CXXFLAGS = --sysroot=$(SYSROOT) $(CPU) -Os -fPIC -std=c++17 -ffunction-sections -fdata-sections $(WARNINGS) $(DEFINES) -DSTATIC_QT
QT_INCLUDES = -I$(QT_DIR)/include -I$(QT_DIR)/include/QtGui -I$(QT_DIR)/include/QtCore
QT_LIBS = -L$(QT_DIR)/plugins/platforms -lqlinuxfb \
          -L$(QT_DIR)/lib -lQt5FbSupport -lQt5ServiceSupport -lQt5FontDatabaseSupport -lQt5EventDispatcherSupport \
          -lQt5InputSupport -lQt5DeviceDiscoverySupport -lQt5KmsSupport -lQt5Gui -lQt5Core \
          -lqtlibpng -lqtharfbuzz -lqtpcre2 -lts -ldrm -lfontconfig -lfreetype -ldl -lm -lpthread
LDFLAGS = --sysroot=$(SYSROOT) $(CPU) -Wl,--gc-sections -Wl,--as-needed \
          -Wl,-rpath-link=$(SYSROOT)/usr/lib/$(MULTIARCH) -Wl,-rpath-link=$(SYSROOT)/lib/$(MULTIARCH)
else
CXX ?= g++
STRIP = strip
OUT = build/host
PKG = $(PKG_CONFIG)
CXXFLAGS = -O2 -g -fPIC -std=c++17 $(WARNINGS) $(DEFINES)
QT_INCLUDES = $(shell $(PKG) --cflags Qt5Gui)
QT_LIBS = $(shell $(PKG) --libs Qt5Gui)
LDFLAGS = -Wl,--as-needed
endif

OTHER_INCLUDES = $(shell $(PKG) --cflags linphone libevent openssl)
# liblinphone.pc of Ubuntu 24.04 lists its dependencies but not itself.
OTHER_LIBS = -llinphone $(shell $(PKG) --libs linphone libevent openssl) -lbctoolbox -lpaho-mqtt3as
INCLUDES = -Isrc $(QT_INCLUDES) $(OTHER_INCLUDES)
OBJECTS = $(SOURCES:src/%.cpp=$(OUT)/%.o)

all: $(OUT)/sippager

$(OUT)/sippager: $(OBJECTS)
	$(CXX) $(LDFLAGS) -o $@ $(OBJECTS) $(QT_LIBS) $(OTHER_LIBS)
ifeq ($(CROSS),1)
	$(STRIP) $@
endif

$(OUT)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

-include $(OBJECTS:.o=.d)

# ---------------------------------------------------------------- PC only
TEST_SOURCES = tests/test_logic.cpp src/config.cpp src/texts.cpp src/sip_rules.cpp src/auth.cpp src/call_log.cpp
build/test_logic: $(TEST_SOURCES) src/*.hpp
	@mkdir -p build
	g++ -O1 -g -std=c++17 $(WARNINGS) -Isrc -o $@ $(TEST_SOURCES) $(shell pkg-config --libs openssl)

test: build/test_logic
	./build/test_logic

PREVIEW_SOURCES = tests/preview.cpp src/screen_model.cpp src/ui/views.cpp src/config.cpp src/texts.cpp src/call_log.cpp src/system.cpp
build/preview-screens: $(PREVIEW_SOURCES) src/*.hpp src/ui/*.hpp
	@mkdir -p build
	g++ -O1 -g -fPIC -std=c++17 $(WARNINGS) -Isrc $(shell pkg-config --cflags Qt5Gui) -o $@ $(PREVIEW_SOURCES) $(shell pkg-config --libs Qt5Gui)

preview: build/preview-screens
	@mkdir -p build/preview
	QT_QPA_PLATFORM=offscreen ./build/preview-screens assets/fonts build/preview

clean:
	rm -rf build

.PHONY: all test preview clean
