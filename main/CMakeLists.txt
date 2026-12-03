idf_component_register(SRCS "Espirometre.c" "runtime.c" "sensor.c"
                    INCLUDE_DIRS "."
					REQUIRES esp_driver_spi esp_timer esp_driver_uart)
idf_build_set_property(COMPILE_OPTIONS "-DMAX_MEM_LEVEL=7" APPEND)
