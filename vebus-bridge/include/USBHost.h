
#pragma once

#include "esp_err.h"

class USBHost
{
public:

    static esp_err_t begin();

    static bool isInitialized();

private:

    static void eventTask(void* arg);

    static bool initialized;
};
