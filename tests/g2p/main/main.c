// Prints what esp-sr's own grapheme-to-phoneme library returns for the wake phrases of CHIPO.
#include <stdio.h>
#include "flite_g2p.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
static void run(void* arg) {
    static const char* const kText[] = {"cheepo", "chee po", "chee poe", "chipo", "cheepoh", "hello world", "jarvis"};
    for (unsigned i = 0; i < sizeof kText / sizeof kText[0]; ++i) {
        char* p = flite_g2p(kText[i], 1);
        printf("G2P|%s|%s|\n", kText[i], p ? p : "(null)");
        fflush(stdout);
    }
    printf("G2P|END\n");
    vTaskDelete(NULL);
}
void app_main(void) { xTaskCreate(run, "g2p", 65536, NULL, 5, NULL); }
