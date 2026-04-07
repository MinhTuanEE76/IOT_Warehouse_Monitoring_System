idf_component_register(SRCS "i2c_simple_main.c"
                    INCLUDE_DIRS "."
                    REQUIRES wificon mqtttcp driver output i2c uart input smtp_client esp_http_client esp_timer)

target_add_binary_data(${COMPONENT_TARGET} "certs/cacert.pem" TEXT)