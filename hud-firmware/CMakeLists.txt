# HUD box (ESP32-C5, or classic ESP32 without the route): iPhone notifications over ANCS and the
# route from the CarPlay dongle -> C1/WYHUD head-up display.
# Build: see README.md
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(hud_esp32)
