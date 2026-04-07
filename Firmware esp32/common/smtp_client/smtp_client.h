/**
 * @file smtp_client.h
 * @brief SMTP Client component for ESP-IDF
 * @version 1.0
 * @date 2025-04-15
 */

 #ifndef SMTP_CLIENT_H
 #define SMTP_CLIENT_H
 
 #include <stdio.h>
 #include <stdint.h>
 #include <stdbool.h>
 #include <stddef.h>
 #include "esp_err.h"
 
 /**
  * @brief Configuration structure for SMTP client
  */
 typedef struct {
     const char *server;           /*!< SMTP server hostname (e.g. smtp.gmail.com) */
     int port;                     /*!< SMTP server port (e.g. 465 for SSL, 587 for STARTTLS) */
     const char *username;         /*!< SMTP username (usually the email address) */
     const char *password;         /*!< SMTP password or App Password */
     bool use_ssl;                 /*!< Use SSL/TLS for connection (true for port 465) */
     bool skip_cert_verify;        /*!< Skip certificate verification (not recommended in production) */
 } smtp_client_config_t;
 
 /**
  * @brief Email message structure
  */
 typedef struct {
     const char *from;             /*!< Sender email address */
     const char *from_name;        /*!< Sender name (optional) */
     const char *to;               /*!< Recipient email address */
     const char *subject;          /*!< Email subject */
     const char *message;          /*!< Email body (plain text) */
 } smtp_email_t;
 
 /**
  * @brief Initialize SMTP client
  * 
  * @param config Pointer to SMTP client configuration
  * @return ESP_OK on success, ESP_FAIL otherwise
  */
 esp_err_t smtp_client_init(const smtp_client_config_t *config);
 
 /**
  * @brief Send an email via SMTP
  * 
  * @param email Pointer to email message to send
  * @return ESP_OK on success, ESP_FAIL otherwise
  * 
  * @note If the last email was sent less than 30 minutes ago, this function will skip sending and return ESP_OK.
  */
 esp_err_t smtp_client_send_email(const smtp_email_t *email);
 
 /**
  * @brief Send an email with attachment (not implemented yet)
  */
 esp_err_t smtp_client_send_email_with_attachment(const smtp_email_t *email,
                                                  const uint8_t *attachment_data,
                                                  size_t attachment_size,
                                                  const char *attachment_name,
                                                  const char *mime_type);
 
 /**
  * @brief Deinitialize SMTP client and free resources
  */
 esp_err_t smtp_client_deinit(void);
 
 #endif /* SMTP_CLIENT_H */
 