// Personal libraries
#include "Espirometre.h"
#include "esp_task_wdt.h"
#include "sensor.h"
#include "runtime.h"

void app_main(void)
{
	config_SPI();
	//config_UART();
	create_tasks();
	esp_task_wdt_deinit();
	printf("Sending data to PC\n");
	while(1){
		while(rdy == 0){}
		rdy = 0;
		process_data();
		send_data();
	}
}
