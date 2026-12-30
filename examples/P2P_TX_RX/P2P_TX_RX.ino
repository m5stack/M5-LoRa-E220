/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
/*
 * @Hardwares: M5Core/M5Atom + Unit LoRaE220-433 (E220-400T22S)
 * @Platform Version: Arduino M5Stack Board Manager v2.0.7
 * @Dependent Library:
 * M5_LoRa_E220: https://github.com/m5stack/M5-LoRa-E220
 * M5Unified: https://github.com/m5stack/M5Unified
 */

#include <M5Unified.h>
#include "M5_LoRa_E220.h"
#include <Arduino.h>

// Default port A. Note: Adjust the TX/RX pins as they may vary between devices.
// For example, AtomS3R TX = 2, RX = 1.
#define UART_TX_GPIO (17)
#define UART_RX_GPIO (16)

// E220-400T22S default channel 23 is 410.125 MHz + 23 * 1 MHz = 433.125 MHz.
// Use the same channel and air data rate on both units.
constexpr uint8_t kChannel = 23;
// Check local rules for the channel, antenna, TX power and airtime before
// enabling button or serial transmission. The lowest power setting is 10 dBm.
constexpr bool kEnableTx = false;

LoRa_E220 lora;
struct LoRaConfigItem_t config;
struct RecvFrame_t data;

/** prototype declaration **/
void LoRaRecvTask(void *pvParameters);
void LoRaSendTask(void *pvParameters);
void LoRaBtnTask(void *pvParameters);
void ReadDataFromConsole(char *msg, int max_msg_len);

void print_log(String info) {
    Serial.println(info);
}

void setup() {
    // put your setup code here, to run once:
    M5.begin();

    Serial.begin(115200);
    delay(1000);  // Serial init wait

    lora.Init(&Serial2, CONFIG_MODE_BAUD, SERIAL_8N1, UART_RX_GPIO,
              UART_TX_GPIO);

    lora.SetDefaultConfigValue(config);

    config.own_address              = 0x0000;
    config.baud_rate                = BAUD_9600;
    config.uart_config              = UART_8N1;
    config.air_data_rate            = DATA_RATE_2_4Kbps;
    config.subpacket_size           = SUBPACKET_200_BYTE;
    config.rssi_ambient_noise_flag  = RSSI_AMBIENT_NOISE_ENABLE;
    config.transmitting_power       = TX_POWER_10dBm;
    config.own_channel              = kChannel;
    config.rssi_byte_flag           = RSSI_BYTE_ENABLE;
    config.transmission_method_type = UART_P2P_MODE;
    config.lbt_flag                 = LBT_ENABLE;  // TX after 2 s even if busy.
    config.wor_cycle                = WOR_2000MS;
    config.encryption_key           = 0x1234;
    config.target_address           = 0x0000;
    config.target_channel           = kChannel;

    // In normal mode the module can transmit UART configuration bytes as data.
    print_log("Set both switches OFF (M0/M1 HIGH), then press a button.");
    do {
        delay(10);
        M5.update();
    } while (!M5.BtnA.wasPressed() && !M5.BtnB.wasPressed() &&
             !M5.BtnC.wasPressed());

    if (lora.InitLoRaSetting(config) != 0) {
        print_log("Configuration failed. Check M0/M1 and restart.");
        return;
    }
    print_log("Set both switches ON (M0/M1 LOW) for normal operation.");

    // マルチタスク
    xTaskCreateUniversal(LoRaRecvTask, "LoRaRecvTask", 8192, NULL, 1, NULL,
                         APP_CPU_NUM);
    if (!kEnableTx) {
        print_log("Receive only. Set kEnableTx to true to enable sending.");
        return;
    }

    print_log("Press a button or enter a line ending in CRLF to send.");
    xTaskCreateUniversal(LoRaSendTask, "LoRaSendTask", 8192, NULL, 1, NULL,
                         APP_CPU_NUM);
    xTaskCreateUniversal(LoRaBtnTask, "LoRaBtnTask", 8192, NULL, 1, NULL,
                         APP_CPU_NUM);
}

void loop() {
    // put your main code here, to run repeatedly:
    delay(1000);
}

void LoRaBtnTask(void *pvParameters) {
    char msg[] = "Hello LoRa!";
    while (1) {
        M5.update();
        if (M5.BtnA.wasPressed() || M5.BtnB.wasPressed() ||
            M5.BtnC.wasPressed()) {
            // ESP32がコンソールから読み込む
            if (lora.SendFrame(config, (uint8_t *)msg, strlen(msg)) == 0) {
                print_log("send succeeded.");
                print_log("");
            } else {
                print_log("send failed.");
                print_log("");
            }
        }
        delay(1);
    }
}

void LoRaRecvTask(void *pvParameters) {
    while (1) {
        if (lora.RecieveFrame(&data) == 0) {
            print_log("recv data:");
            for (int i = 0; i < data.recv_data_len; i++) {
                Serial.printf("%c", data.recv_data[i]);
            }
            print_log("");
            print_log("hex dump:");
            for (int i = 0; i < data.recv_data_len; i++) {
                Serial.printf("%02x ", data.recv_data[i]);
            }
            Serial.printf("\n");
            Serial.printf("RSSI: %d dBm\n", data.rssi);
            Serial.printf("\n");
            Serial.flush();
        }

        delay(1);
    }
}

void LoRaSendTask(void *pvParameters) {
    while (1) {
        char msg[201] = {0};  // Up to 200 payload bytes plus a terminator.
        // ESP32がコンソールから読み込む
        ReadDataFromConsole(msg, sizeof(msg) - 1);
        if (lora.SendFrame(config, (uint8_t *)msg, strlen(msg)) == 0) {
            print_log("send succeeded.");
            print_log("");
        } else {
            print_log("send failed.");
            print_log("");
        }

        Serial.flush();

        delay(1);
    }
}

void ReadDataFromConsole(char *msg, int max_msg_len) {
    int len       = 0;
    char *start_p = msg;

    while (len < max_msg_len) {
        if (Serial.available() > 0) {
            char incoming_byte = Serial.read();
            if (incoming_byte == 0x00 || incoming_byte > 0x7F) continue;
            *(start_p + len) = incoming_byte;
            // 最短で3文字(1文字 + CR LF)
            if (incoming_byte == 0x0a && len >= 2 &&
                (*(start_p + len - 1)) == 0x0d) {
                break;
            }
            len++;
        }
        delay(1);
    }

    // msgからCR LFを削除
    len = strlen(msg);
    for (int i = 0; i < len; i++) {
        if (msg[i] == 0x0D || msg[i] == 0x0A) {
            msg[i] = '\0';
        }
    }
}
