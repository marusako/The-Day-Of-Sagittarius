#include "app.h"

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int showCmd) {
    return tdos::win::runApp(inst, showCmd);
}
