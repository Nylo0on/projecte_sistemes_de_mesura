#include "runtime.h"
#include "sensor.h"
#include "Espirometre.h"
#include "esp_timer.h"
#include <stdint.h>
#include <stdio.h>
//#include <sys/types.h>
#include "zconf.h"
#include "zlib.h"

// Global variables
SemaphoreHandle_t smph = NULL;
TaskHandle_t env_handle, spi_handle;
char str_buff[BUFF_SIZE+1] = {0};
send_t send[HBLOCK_SIZE] = {0};
//uint32_t bias = 0, variance = 0;

void create_tasks(){
	//xTaskCreate(get_env_var, "ENV", 1*KB, NULL, 10, &env_handle);
	esp_timer_handle_t thdl;
	esp_timer_create_args_t tcfg = {
		.arg = NULL,
		.callback = read_SPI,
		.name = "Pressure",
		.skip_unhandled_events = 1
	};
	esp_timer_create(&tcfg, &thdl);
	esp_timer_start_periodic(thdl, 500);
}

uint32_t process_data(){
	uint16_t i;
	for(i = 0; i < HBLOCK_SIZE; i++){
		send[i].time = data[i+block].dt;
		send[i].flow = (data[i+block].data>>16)&0x3fff;
		send[i].temperature = env_var.temp;
		send[i].humidity = env_var.hum;
		send[i].atm = env_var.press;
	}
	return ESP_OK;
}

uint32_t send_data(){
	uint32_t i, len = 0;
	for(i = 0; i < HBLOCK_SIZE; i++){
		len += sprintf(str_buff+23*i, "%03lu,%05lu,%03.1f,%03.1f,%04.2f\n",
				(uint32_t) send[i].time,
				send[i].flow,
				send[i].temperature,
				send[i].humidity,
				send[i].atm);
	}
	str_buff[len] = '\0';
	if(reduce(str_buff, &len) == -1){
		printf("Error");
		return -1;
	}
	printf("%lu\n", len);
	fwrite(str_buff, 1, len, stdout);
	fflush(stdout);
	return ESP_OK;
}

int reduce(char *buff, uint32_t *len){
	if(compress((Bytef *)buff, (uLongf *)len,(Bytef *) buff, *len) != Z_OK){
		return -1;
	}
	return 0;
}
