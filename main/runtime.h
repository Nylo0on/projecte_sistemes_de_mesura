#ifndef RUNTIME_H

#include "freertos/idf_additions.h"
#include <stdint.h>
#include "Espirometre.h"

#define BUFF_SIZE (23*HBLOCK_SIZE)

typedef struct {
	uint32_t time;
	uint32_t flow;
	float temperature;
	float humidity;
	float atm;
} send_t;

// Global variables
extern SemaphoreHandle_t smph;
extern TaskHandle_t env_handle;
extern char str_buff[];
extern send_t send[HBLOCK_SIZE];
//extern uint32_t bias, variance;
/**
 * @brief		Create the tasks that will be running all the time
 */
void create_tasks();

/**
 * @breif		Process the data reicived from the sensor
 *
 * @return		Returns the success code
 */
uint32_t process_data();

/**
 * @breif		Sends the processed data to the computer
 *
 * @return		Returns the success code
 */
uint32_t send_data();

int reduce(char *buff, uint32_t *len);
#endif /* RUNTIME_H */
