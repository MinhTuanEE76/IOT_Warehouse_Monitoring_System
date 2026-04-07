/*
 * i2c_simple_main.c - Ứng dụng ESP32 đọc cảm biến và gửi MQTT/Email cảnh báo
 */

 #include <stdio.h>
 #include <stdint.h>
 #include <stddef.h>
 #include <string.h>
 #include <stdbool.h>
 
 #include "freertos/FreeRTOS.h"
 #include "freertos/task.h"
 #include "freertos/queue.h"
 #include "esp_log.h"
 
 #include "esp_http_client.h"
 #include "esp_timer.h"
 
 #include "i2c.h"
 #include "wificon.h"
 #include "mqtttcp.h"
 #include "output.h"
 #include "uart.h"
 #include "input.h"
 #include "smtp_client.h"
 #define WIFI_SSID        "The Huy"
 #define WIFI_PASS        "11111111?"
 
 #define URI              "mqtt://mqtt.thingsboard.cloud"
 #define PORT             1883
 #define USERNAME         "r9tubdVh6ELkB6uDtyoX"
 #define TOPIC            "v1/devices/me/telemetry"
 
 #define NUM_PHONE        "0359563407"
 #define EN               GPIO_NUM_15
 
 #define TEMP_THRESHOLD   30.0f
 #define HUM_THRESHOLD    70.0f
 #define WATER_THRESHOLD  1
 
 // Địa chỉ API Node.js, thay đổi cho phù hợp
 #define WEB_SERVER_URL   "https://esp32-server-production-e989.up.railway.app/api/sensor-data"
 
 static const char *TAG = "esp32";
 extern const uint8_t cacert_pem_start[] asm("_binary_cacert_pem_start");
 extern const uint8_t cacert_pem_end[]   asm("_binary_cacert_pem_end");
 
 static float t2, h2;
 static bool temp_alert_sent  = false;
 static bool hum_alert_sent   = false;
 static bool water_alert_sent = false;
 
 char cmd[100];
 QueueHandle_t emailQueue;
 
 typedef struct {
     char subject[64];
     char message[256];
 } email_alert_t;
 
 //--------------------------------------------------------------------------------
 // Hàm gửi email
 //--------------------------------------------------------------------------------
 void send_alert_email(const char* subject, const char* message) {
     smtp_client_config_t smtp_cfg = {
         .server          = "smtp.gmail.com",
         .port            = 465,
         .username        = "tuan.nguyen2115179bk@hcmut.edu.vn",
         .password        = "iwxfyzmkkqkmmbdp",
         .use_ssl         = true,
         .skip_cert_verify= true
     };
     if (smtp_client_init(&smtp_cfg) != ESP_OK) {
         ESP_LOGE(TAG, "Failed to initialize SMTP client");
         return;
     }
 
     smtp_email_t email = {
         .from      = "tuan.nguyen2115179bk@hcmut.edu.vn",
         .from_name = "ESP32 Alert System",
         .to        = "tuannguyenminh430@gmail.com",
         .subject   = (char*)subject,
         .message   = (char*)message
     };
 
     if (smtp_client_send_email(&email) == ESP_OK) {
         ESP_LOGI(TAG, "Email sent successfully");
     } else {
         ESP_LOGE(TAG, "Failed to send email");
     }
     smtp_client_deinit();
 }
 
 //--------------------------------------------------------------------------------
 // Task để xử lý gửi email từ queue
 //--------------------------------------------------------------------------------
 void email_task(void *arg) {
     email_alert_t alert;
     while (1) {
         if (xQueueReceive(emailQueue, &alert, portMAX_DELAY) == pdPASS) {
             send_alert_email(alert.subject, alert.message);
         }
     }
 }
 
 //--------------------------------------------------------------------------------
 // Kết nối Wi‑Fi
 //--------------------------------------------------------------------------------
 static void connect_wifi(const char* ssid, const char* password) {
     tutorial_init();
     esp_err_t ret = tutorial_connect((char*)ssid, (char*)password);
     if (ret == ESP_OK) {
         ESP_LOGI(TAG, "Connected to Wi-Fi");
     } else {
         ESP_LOGE(TAG, "Failed to connect to Wi-Fi");
     }
 }
 
 //--------------------------------------------------------------------------------
 // Hàm POST telemetry lên WebAPI mỗi khi được gọi
 //--------------------------------------------------------------------------------
 static esp_err_t http_post_telemetry(float temperature, float humidity, int water_level) {
    int64_t ts = esp_timer_get_time() / 1000; // ms
    char post_data[128];
    int len = snprintf(post_data, sizeof(post_data),
    "{\"temperature\": %.2f, \"humidity\": %.2f, \"waterLevel\": %d}",
    temperature, humidity, water_level);
    // ⚠️ Không để cert_pem = NULL, mà để = ""

    esp_http_client_config_t config = {
        .url            = WEB_SERVER_URL,
        .method         = HTTP_METHOD_POST,
        .cert_pem       = (const char *)cacert_pem_start,
        .transport_type = HTTP_TRANSPORT_OVER_SSL,
        .timeout_ms     = 5000
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) {
        ESP_LOGE(TAG, "Failed to init HTTP client");
        return ESP_FAIL;
    }

    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_post_field(client, post_data, len);

    esp_err_t err = esp_http_client_perform(client);
    if (err == ESP_OK) {
        int status = esp_http_client_get_status_code(client);
        ESP_LOGI(TAG, "HTTP POST status = %d", status);
    } else {
        ESP_LOGE(TAG, "HTTP POST failed: %s", esp_err_to_name(err));
    }

    esp_http_client_cleanup(client);
    return err;
}
 
 //--------------------------------------------------------------------------------
 // Task gửi MQTT lên ThingsBoard + cảnh báo Email/SMS, đồng thời đếm để POST HTTP mỗi 1p
 //--------------------------------------------------------------------------------
 void send_mqtt(void *arg) {
     int temp_alert_counter = 0;
     int hum_alert_counter  = 0;
     int http_counter       = 0;
 
     while (1) {
         // 1) Đọc sensor
         t2 = task_i2c('T');
         h2 = task_i2c('H');
 
         // 2) Gửi MQTT lên ThingsBoard
         char data[64];
         snprintf(data, sizeof(data), "{\"tem\": %.2f}", t2);
         mqtt_send_task(TOPIC, data);
         snprintf(data, sizeof(data), "{\"hum\": %.2f}", h2);
         mqtt_send_task(TOPIC, data);
 
         // 3) Cảnh báo nhiệt độ
         if (t2 > TEMP_THRESHOLD) {
             if (!temp_alert_sent || temp_alert_counter >= 6) {
                 email_alert_t alert = {"Temperature Alert", "Temperature exceeded threshold!"};
                 xQueueSend(emailQueue, &alert, portMAX_DELAY);
                 temp_alert_sent = true;
                 temp_alert_counter = 0;
             }
             temp_alert_counter++;
         } else {
             temp_alert_sent = false;
             temp_alert_counter = 0;
         }
 
         // 4) Cảnh báo độ ẩm
         if (h2 > HUM_THRESHOLD) {
             if (!hum_alert_sent || hum_alert_counter >= 6) {
                 email_alert_t alert = {"Humidity Alert", "Humidity exceeded threshold!"};
                 xQueueSend(emailQueue, &alert, portMAX_DELAY);
                 hum_alert_sent = true;
                 hum_alert_counter = 0;
             }
             hum_alert_counter++;
         } else {
             hum_alert_sent = false;
             hum_alert_counter = 0;
         }
 
         // 5) Đếm để POST HTTP mỗi 6 lần (6×10s = ~60s)
         http_counter++;
         if (http_counter >= 6) {
             int wlevel = get_level(14);
             if (http_post_telemetry(t2, h2, wlevel) != ESP_OK) {
                 ESP_LOGW(TAG, "Failed to POST telemetry");
             }
             http_counter = 0;
         }
 
         // 6) Delay 10s
         vTaskDelay(pdMS_TO_TICKS(10000));
     }
 }
 
 //--------------------------------------------------------------------------------
 // Callback UART để gửi SMS khi có lệnh "check"
 //--------------------------------------------------------------------------------
 void process_mess(char *c) {
     if (strstr(c, "check")) {
         t2 = task_i2c('T');
         h2 = task_i2c('H');
         sprintf(cmd, "temperature: %.2f *C\nhumidity: %.2f %%", t2, h2);
         send_sms(NUM_PHONE, cmd);
     }
 }
 
 //--------------------------------------------------------------------------------
 // Task đọc mức nước, gọi Call/SMS/Email khi vượt ngưỡng
 //--------------------------------------------------------------------------------
 void sensor(void* arg) {
     int water_level;
     int alert_counter = 0;
 
     while (1) {
         water_level = get_level(14);
         if (water_level >= WATER_THRESHOLD) {
             if (!water_alert_sent || alert_counter >= 60) {
                 make_call(NUM_PHONE);
                 email_alert_t alert = {
                     .subject = "Water Level Alert",
                     .message = "Water level exceeded safe threshold!"
                 };
                 xQueueSend(emailQueue, &alert, portMAX_DELAY);
                 water_alert_sent = true;
                 alert_counter = 0;
             }
             alert_counter++;
         } else {
             water_alert_sent = false;
             alert_counter = 0;
         }
         vTaskDelay(pdMS_TO_TICKS(1000));
     }
 }
 
 //--------------------------------------------------------------------------------
 // app_main
 //--------------------------------------------------------------------------------
 void app_main() {
     init(EN);
     set_level(EN, 0);
 
     emailQueue = xQueueCreate(10, sizeof(email_alert_t));
     xTaskCreate(email_task, "email_task", 4096, NULL, 1, NULL);
 
     init_input(14);
     i2c_master_init();
     call_back_uart(&process_mess);
     module_sim();
 
     connect_wifi(WIFI_SSID, WIFI_PASS);
 
     smtp_client_config_t smtp_cfg = {
         .server          = "smtp.gmail.com",
         .port            = 465,
         .username        = "tuan.nguyen2115179bk@hcmut.edu.vn",
         .password        = "iwxfyzmkkqkmmbdp",
         .use_ssl         = true,
         .skip_cert_verify= true
     };
     smtp_client_init(&smtp_cfg);
 
     connect_mqtt(URI, PORT, USERNAME);
     xTaskCreate(send_mqtt, "send_mqtt", 4096, NULL, 1, NULL);
     xTaskCreate(sensor,    "sensor",    2048, NULL, 2, NULL);
 }