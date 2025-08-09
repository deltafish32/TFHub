#include <Arduino.h>
#include <Wire.h>
#include <vector>

#include <WiFi.h>
#include <esp_now.h>


#define ESP_NOW_HUB_I2C_ADDR	0x15

#ifdef CONFIG_IDF_TARGET_ESP32S3
#define PIN_SDA 8
#define PIN_SCL 9
#endif

#ifdef CONFIG_IDF_TARGET_ESP32C3
#define PIN_SDA 6
#define PIN_SCL 7
#endif



std::vector<std::vector<uint8_t>> esp_now_queue;
static const size_t ESP_NOW_QUEUE_MAX = 16;


uint32_t tick;


enum {
  COMM_RL = 0, // read data length
  COMM_RD, // read data
  COMM_RM, // read mac address
};

uint8_t comm_mode = 0;


static uint8_t calcChecksum(const uint8_t* data, size_t len) {
	uint32_t checksum = 0;
	
	for (size_t i = 0; i < len; i++) {
		checksum += data[i];
	}
	
	return (uint8_t)checksum;
}


void onWireReceive(int) {
  uint8_t buffer[3];
  size_t buffer_read = Wire.readBytes(buffer, 3);

  if (buffer_read == 3) {
    uint8_t checksum = calcChecksum(buffer, 2);
    if (checksum == buffer[2]) {
      if (buffer[0] == 'R' && buffer[1] == 'L') {
        comm_mode = COMM_RL;
      }
      if (buffer[0] == 'R' && buffer[1] == 'D') {
        comm_mode = COMM_RD;
      }
      if (buffer[0] == 'R' && buffer[1] == 'M') {
        comm_mode = COMM_RM;
      }
    }
  }
}


void onWireRequest() {
  switch (comm_mode) {
  case COMM_RL:
    if (!esp_now_queue.empty()) {
      size_t data_len = std::min((size_t)UINT8_MAX, esp_now_queue.front().size());
      uint8_t checksum = data_len;

      Wire.write((uint8_t)data_len);
      Wire.write(checksum);
    }
    else {
      Wire.write(0);
      Wire.write(0);
    }
    break;
  case COMM_RD:
    if (!esp_now_queue.empty()) {
      const auto& front = esp_now_queue.front();
      size_t data_len = std::min((size_t)UINT8_MAX, front.size());
      uint8_t checksum = calcChecksum(&front[0], data_len);
      
      Wire.write(&front[0], data_len);
      Wire.write(checksum);

      esp_now_queue.erase(esp_now_queue.begin());
    }
    break;
  case COMM_RM:
    if (1) {
      uint8_t mac[6];
      WiFi.macAddress(mac);
      uint8_t checksum = calcChecksum(mac, sizeof(mac));

      Wire.write(mac, sizeof(mac));
      Wire.write(checksum);
    }
    break;
  }
  
}


void setup() {
  Serial.begin(115200);

	Wire.begin(ESP_NOW_HUB_I2C_ADDR, PIN_SDA, PIN_SCL, 0);
  Wire.onReceive(onWireReceive);
	Wire.onRequest(onWireRequest);
  
  WiFi.mode(WIFI_STA);

  if (esp_now_init() != ESP_OK) {
    Serial.println("Error initializing ESP-NOW");
  }
  
  esp_now_register_recv_cb([](const uint8_t * mac, const uint8_t *incomingData, int len) {
    Serial.printf("[%02x:%02x:%02x:%02x:%02x:%02x] ", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    Serial.write(incomingData, len);
    Serial.print('\n');

    while (esp_now_queue.size() >= ESP_NOW_QUEUE_MAX) {
      esp_now_queue.erase(esp_now_queue.begin());
    }

    std::vector<uint8_t> buffer;
    for (int i = 0; i < 6; i++) {
      buffer.push_back(mac[i]);
    }
    for (int i = 0; i < len; i++) {
      buffer.push_back(incomingData[i]);
    }
    esp_now_queue.push_back(buffer);

    });

  tick = millis();
}


void loop() {
  uint32_t cur_tick = millis();

  if (cur_tick - tick >= 1000) {
    tick = cur_tick;

    Serial.print("MAC: ");
    Serial.println(WiFi.macAddress());
  }
}
