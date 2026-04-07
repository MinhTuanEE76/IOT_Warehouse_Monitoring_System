idf_component_register(SRCS "smtp_client.c"
                       REQUIRES mbedtls esp_timer
                       INCLUDE_DIRS "."        )  # Thêm các phụ thuộc cần thiết
