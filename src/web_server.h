#pragma once

#include <WebServer.h>

void setupWebServer();
void webLoop();
// True while a web/GitHub OTA upload/download is active (used by the headless
// onboard status LED to show a white fast blink).
bool webOtaActive();
