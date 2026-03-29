#include "headers.h"

char vendor_oui[3] = {0x01, 0x02, 0x03};
char *data_to_stuff;
float tsens_out = 0.0;
int packetLossCount = 0;
int successPacketcount = 0;
int totalPacketsGenerated = 0;
int driverError = 0;
unsigned long startTime = get_usecs();
unsigned long currentTime;
bool Scan_Done_Flag = false;

// effort: 1-Best delivery  2-Guaranteed delivery 3-UDP delivery
int effort = 2;
// UDP broadcast or Unicast
bool broadcastUDP = false;
// Sequence number expected in PRes frame.
int ack_seq_num = -1;
// command code
int cmd = 0;
// receive probe response frame sum number.
int ack_sum = 0;
// max ms per channel to scan. 150 500 180
uint32_t max_ms_per_chan = 150;
// min ms per channel to scan. 80 300 120
uint32_t min_ms_per_chan = 80;
// esp err statue.
esp_err_t ret;
// scan ap list size. range 0-20 default 10.
#define DEFAULT_SCAN_LIST_SIZE 20
// MAC address of AP Server.
uint8_t APbssid[6];
// SSID of AP Server.
uint8_t APssid[33];
// channel of AP Server.
uint8_t APchannel;
// AP Server message valid flag.
bool APmsg_vaild = false;
// wait time after one packet sended.
uint32_t wait_time_ms = 730;
// sleep time after one packet sended. 1(70ms) 40(100ms) 230(500ms) 730(1s) 1730(2s)
uint32_t sleep_time_ms = 730;
// max scan fail retry times.
int max_scan_retry_times = 4;
// max ack fail retry times.
int max_ack_retry_times = 4;
// DHT11
uint8_t Humi, Humi_decimal, Temp, Temp_decimal;

/*
 * We can stuff max 249 bytes data of IEs in a PReq frame.
 *
 * Each IE can be max 257 bytes out of which 3 or 5 bytes are for
 * OUI (Organizationally Unique Identifier), 1 byte for vendor specific type, 1 byte for length,
 * 1 byte for oui type and 249 bytes for data.
 *
 * IEs will be structured inside a PReq packet as follows:
 *
 * IE0 Data: Seq. Number | Timestamp | More Fragment Bit
 * IE1...N Data: Data
 *
 * We will reserve 8 bytes for Seq. Number, 18 bytes for Timestamp, and 1 byte for More Fragment Bit,
 * So a total of 5 (reserved) + 1(oui type) + 8 + 18 + 1 = 33 bytes.
 */
// only allow one data ie. 249
int ies_max_data_size = 249;

extern "C"
{
  void app_main(void);
}

static void event_handler(void *arg, esp_event_base_t event_base,
                          int32_t event_id, void *event_data)
{
  if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_SCAN_DONE)
  {
    Scan_Done_Flag = true;
    // struct timeval data_tx_tv;
    // gettimeofday(&data_tx_tv, NULL);
    // printf("Scan_Done_FlagTimestamp (in ms): %012u%06u\n", (unsigned int)data_tx_tv.tv_sec, (unsigned int)data_tx_tv.tv_usec);
  }
}

void ie_callback(void *buffer, wifi_vendor_ie_type_t type, const uint8_t sa[6], const vendor_ie_data_t *vnd_ie, int rssi)
{
  if (type == WIFI_VND_IE_TYPE_PROBE_RESP && vnd_ie->element_id == WIFI_VENDOR_IE_ELEMENT_ID)
  {
    // printf("vendor_oui:%02X:%02X:%02X\n", vnd_ie->vendor_oui[0], vnd_ie->vendor_oui[1], vnd_ie->vendor_oui[2]);
    if (vnd_ie->length > 3 && memcmp(vnd_ie->vendor_oui, &vendor_oui, 3) == 0)
    {
      memcpy(APbssid, sa, 6);
      // printf("APbssid:%02X:%02X:%02X:%02X:%02X:%02X\n", APbssid[0], APbssid[1], APbssid[2], APbssid[3], APbssid[4], APbssid[5]);

      int i, j;
      if (vnd_ie->length == 16)
      {
        char *ack_seq_num_str = (char *)malloc(9 * sizeof(char));
        j = 0;
        for (i = 0; i < 8; i++)
        {
          ack_seq_num_str[j] = vnd_ie->payload[i];
          j++;
        }
        ack_seq_num_str[j] = '\0';
        printf("payload:%s\n", vnd_ie->payload);
        ack_sum++;
        ack_seq_num = atoi(ack_seq_num_str);
        printf("ack_seq_num:%d\n", ack_seq_num);
        free(ack_seq_num_str);

        char *cmd_str = (char *)malloc(5 * sizeof(char));
        j = 0;
        for (i = 0; i < 4; i++)
        {
          cmd_str[j] = vnd_ie->payload[i + 8];
          j++;
        }
        cmd_str[j] = '\0';
        cmd = atoi(cmd_str);
        printf("cmd:%d\n", cmd);
        free(cmd_str);
      }
      else if (vnd_ie->length == 8)
      {
        char *cmd_str = (char *)malloc(5 * sizeof(char));
        j = 0;
        for (i = 0; i < 4; i++)
        {
          cmd_str[j] = vnd_ie->payload[i];
          j++;
        }
        cmd_str[j] = '\0';
        printf("payload:%s\n", vnd_ie->payload);
        cmd = atoi(cmd_str);
        printf("cmd:%d\n", cmd);
        free(cmd_str);
      }

      // struct timeval data_tx_tv;
      // gettimeofday(&data_tx_tv, NULL);
      // printf("getAckTimestamp (in ms): %012u%06u\n", (unsigned int)data_tx_tv.tv_sec, (unsigned int)data_tx_tv.tv_usec);
      if (APmsg_vaild)
        ESP_ERROR_CHECK(esp_wifi_scan_stop());
    }
  }
}

void wifi_init()
{
  ESP_ERROR_CHECK(nvs_flash_init());
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());
  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&cfg));
  ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
  ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, NULL));
  if (effort != 3)
  {
    ESP_ERROR_CHECK(esp_wifi_set_vendor_ie_cb(ie_callback, NULL));
  }
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  // ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
  // ESP_ERROR_CHECK(esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_11B));
  ESP_ERROR_CHECK(esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20));
  ESP_ERROR_CHECK(esp_wifi_start());
  // ESP_ERROR_CHECK(esp_wifi_set_max_tx_power(78));
  // ESP_ERROR_CHECK(esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE));
  // ESP_ERROR_CHECK(esp_wifi_disconnect());
}

esp_err_t wifi_startScanner(bool show_hidden, bool passive, bool block, uint8_t *ssid, uint8_t *bssid, uint8_t channel, uint32_t max_ms_per_chan)
{
  wifi_scan_config_t scanCfg;
  scanCfg.ssid = ssid;       // NULL
  scanCfg.bssid = bssid;     // NULL
  scanCfg.channel = channel; // 0
  scanCfg.show_hidden = show_hidden;
  if (passive)
  {
    scanCfg.scan_type = WIFI_SCAN_TYPE_PASSIVE;
    scanCfg.scan_time.passive = max_ms_per_chan;
  }
  else
  {
    scanCfg.scan_type = WIFI_SCAN_TYPE_ACTIVE;
    scanCfg.scan_time.active.min = min_ms_per_chan;
    scanCfg.scan_time.active.max = max_ms_per_chan;
  }
  return esp_wifi_scan_start(&scanCfg, block); // true block false unblock
}

bool getAPmsg()
{
  uint16_t number = DEFAULT_SCAN_LIST_SIZE;
  wifi_ap_record_t ap_info[DEFAULT_SCAN_LIST_SIZE];
  uint16_t ap_count = 0;
  memset(ap_info, 0, sizeof(ap_info));
  ESP_ERROR_CHECK(esp_wifi_scan_get_ap_records(&number, ap_info));
  ESP_ERROR_CHECK(esp_wifi_scan_get_ap_num(&ap_count));
  printf("ap_count:%d\n", ap_count);
  for (int i = 0; (i < DEFAULT_SCAN_LIST_SIZE) && (i < ap_count); i++)
  {
    printf("APssid:%s APbssid:%02X:%02X:%02X:%02X:%02X:%02X\n", ap_info[i].ssid, ap_info[i].bssid[0], ap_info[i].bssid[1], ap_info[i].bssid[2], ap_info[i].bssid[3], ap_info[i].bssid[4], ap_info[i].bssid[5]);
    if (memcmp(&ap_info[i].bssid, APbssid, 6) == 0)
    {
      memcpy(APssid, &ap_info[i].ssid, 33);
      APchannel = ap_info[i].primary;
      printf("APchannel:%d APssid:%s APbssid:%02X:%02X:%02X:%02X:%02X:%02X\n", APchannel, APssid, APbssid[0], APbssid[1], APbssid[2], APbssid[3], APbssid[4], APbssid[5]);
      return true;
    }
  }
  return false;
}

void TempSensor(void *arg)
{
  // Initialize touch pad peripheral, it will start a timer to run a filter
  // printf("Initializing Temperature sensor\n");
  temp_sensor_config_t temp_sensor = TSENS_CONFIG_DEFAULT();
  temp_sensor_get_config(&temp_sensor);
  // printf("default dac %d, clk_div %d", temp_sensor.dac_offset, temp_sensor.clk_div);
  temp_sensor.dac_offset = TSENS_DAC_DEFAULT; // DEFAULT: range:-10℃ ~  80℃, error < 1℃.
  temp_sensor_set_config(temp_sensor);
  temp_sensor_start();
  printf("Temperature sensor started\n");
  while (1)
  {
    if (cmd == 2) // sleep
    {
      // delay_ms(2000);
      // esp_task_wdt_reset();
      vTaskDelete(NULL);
    }
    else
    {
      delay_ms(3000);
      temp_sensor_read_celsius(&tsens_out);
      printf("Temperature out celsius %f C\n", tsens_out);
    }
  }
  vTaskDelete(NULL);
}

void DHT11TempSenor(void *arg)
{
  while (1)
  {
    if (cmd == 2) // sleep
    {
      // delay_ms(2000);
      // esp_task_wdt_reset();
      vTaskDelete(NULL);
    }
    else
    {
      delay_ms(1600);
      DHT11(&Temp, &Temp_decimal, &Humi, &Humi_decimal); //读取温湿度
      printf("\nTemp=%d.%d C Humi=%d.%d %%RH\n", Temp, Temp_decimal, Humi, Humi_decimal);
    }
  }
  vTaskDelete(NULL);
}

void TransTask(void *arg)
{
  if (effort == 1)
  {
    printf("\nEffort: Best delivery\n");
  }
  else if (effort == 2)
  {
    printf("\nEffort: Guaranteed delivery\n");
  }
  else if (effort == 3)
  {
    max_ms_per_chan = 25; // broadcastUDP true 50 false 25
    min_ms_per_chan = 0;
    printf("\nEffort: UDP delivery\n");
  }

  while (1)
  {
    if (cmd == 2) // sleep
    {
      while (1)
      {
        APmsg_vaild = false;

        ret = esp_wifi_set_vendor_ie(false, WIFI_VND_IE_TYPE_PROBE_REQ, WIFI_VND_IE_ID_0, NULL);
        auto *vendor_data_1 = (vendor_ie_data_t *)malloc(sizeof(vendor_ie_data_t));
        vendor_data_1->element_id = WIFI_VENDOR_IE_ELEMENT_ID;
        vendor_data_1->length = 4;
        memcpy(vendor_data_1->vendor_oui, &vendor_oui, sizeof(vendor_oui));
        vendor_data_1->vendor_oui_type = 0xFF;
        ret = esp_wifi_set_vendor_ie(true, WIFI_VND_IE_TYPE_PROBE_REQ, WIFI_VND_IE_ID_0, vendor_data_1);
        if (ret != ESP_OK)
        {
          printf("Failed to set vendor IE, ret: %u\n", ret);
        }
        free(vendor_data_1);

        wifi_startScanner(false, false, true, NULL, NULL, 0, 120);

        if (cmd == 1)
        {
          printf("wakeup...\n");
          // xTaskCreate(TempSensor, "temp", 2048, NULL, 3, NULL);
          // xTaskCreate(DHT11TempSenor, "temp", 2048, NULL, 3, NULL);
          break;
        }
        printf("sleep...\n");
        ESP_ERROR_CHECK(esp_sleep_enable_timer_wakeup(6000000));
        ESP_ERROR_CHECK(esp_light_sleep_start());
      }
    }

    // data_to_stuff = (char *)malloc(11);
    // sprintf(data_to_stuff, "data=%.2f", tsens_out);

    DHT11(&Temp, &Temp_decimal, &Humi, &Humi_decimal); //读取温湿度
    printf("\nTemp=%d.%d C Humi=%d.%d %%RH\n", Temp, Temp_decimal, Humi, Humi_decimal);

    data_to_stuff = (char *)malloc(20);
    sprintf(data_to_stuff, "%hu.%hu-t%hu.%hu-h", Temp, Temp_decimal, Humi, Humi_decimal);

    // for test 249
    // data_to_stuff = (char *)malloc(250);
    // sprintf(data_to_stuff, "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");

    // long message
    // data_to_stuff = (char *)malloc(681);
    // sprintf(data_to_stuff, "this small book contains a fairy tale,a story about many things.first of all,innocence of childhood and love.the prince loves his roses,but felt disappointed by something the rose said.as doubt grows, he decides to explore other planet.the little prince discovers that his rose is not the only one of its kind,there are thousands of them in a garden,but then he realizes that his rose is special \" because it is she that i have watered; because it is she that i have put under the glass globe; because it is she that i have sheltered behind the screen\".the fox teaches the prince \" it is only with the heart that one can see rightly; what is essential is invisible to the eye \"-m");

    // Sequence number of the current PReq frame.
    int seq_num = 0;
    // Sequence number expected in PRes frame.
    ack_seq_num = -1;
    // Retries left for sending a scan request.
    // Each retry will occur after 1s.
    int scan_retries_left = max_scan_retry_times;
    // Retries left for resending the PReq frame is wrong ACK is received.
    // Each retry will occur after 1s.
    int ack_retries_left = max_ack_retry_times;
    // How much data we need to stuff inside PReq frames.
    int len_data_to_stuff = strlen(data_to_stuff);
    // How much data we have already stufed inside PReq frames.
    int len_data_already_stuffed = 0;

    // Current Timestamp (in ms). This will be same for all the PReq frames.
    struct timeval data_origin_tv;
    gettimeofday(&data_origin_tv, NULL);
    unsigned int data_origin_ts = data_origin_tv.tv_sec;
    unsigned int data_origin_ts_usec = data_origin_tv.tv_usec;
    char data_origin_ts_str[19];
    sprintf(data_origin_ts_str, "%012u%06u", data_origin_ts, data_origin_ts_usec);
    printf("\n======================================\n");
    printf("\nTimestamp (in ms): %s\n", data_origin_ts_str);
    printf("\n======================================\n");

    // Continue untill we have no more data to stuff.
    while (len_data_already_stuffed < len_data_to_stuff)
    {
      char *data;
      // Index in our 'data_to_stuff' string from where we will start stuffing.
      int data_start_idx = seq_num * ies_max_data_size;
      // More fragment bit.
      int mfb;
      // Check if we have more than [ies_max_data_size] bytes of data to stuff.
      // If so, we will need more PReq frames to stuff the data, i.e. mfb = 1.
      if (len_data_to_stuff - len_data_already_stuffed > ies_max_data_size)
      {
        data = (char *)calloc(ies_max_data_size + 1, sizeof(char *));
        memcpy(data, &data_to_stuff[data_start_idx], ies_max_data_size);
        data[ies_max_data_size] = '\0';
        len_data_already_stuffed += ies_max_data_size;
        mfb = 1;
      }
      else
      { // This is the last stuffed PReq frame we will send. mfb will be 0.
        // Amount of data left to stuff.
        int len_data_left = len_data_to_stuff - len_data_already_stuffed;
        data = (char *)calloc(len_data_left + 1, sizeof(char *));
        memcpy(data, &data_to_stuff[data_start_idx], len_data_left);
        data[len_data_left] = '\0';
        len_data_already_stuffed = len_data_to_stuff;
        mfb = 0;
      }

      // The first IE contains the sequence number, timestamp, and more fragment bit.

      // Sequence number. 8
      char seq_num_str[9];
      // More fragment bit. 1
      char mfb_str[2];
      // Additional data that we will send in the first IE. 27
      char additional_data[28];
      sprintf(seq_num_str, "%08d", seq_num);
      sprintf(mfb_str, "%d", mfb);
      strcpy(additional_data, seq_num_str);        // 8
      strcat(additional_data, data_origin_ts_str); // 18
      strcat(additional_data, mfb_str);            // 1

      while (1)
      { // Data transmission timestamp.
        struct timeval data_tx_tv;
        gettimeofday(&data_tx_tv, NULL);
        printf("\nData transmission timestamp (in ms): %012u%06u\n", (unsigned int)data_tx_tv.tv_sec, (unsigned int)data_tx_tv.tv_usec);
        printf("Probe stuffing.........................................\n");

        ret = esp_wifi_set_vendor_ie(false, WIFI_VND_IE_TYPE_PROBE_REQ, WIFI_VND_IE_ID_0, NULL);
        auto *vendor_data_1 = (vendor_ie_data_t *)malloc(sizeof(vendor_ie_data_t) + strlen(additional_data));
        vendor_data_1->element_id = WIFI_VENDOR_IE_ELEMENT_ID;
        vendor_data_1->length = strlen(additional_data) + 4;
        memcpy(vendor_data_1->payload, &additional_data, strlen(additional_data));
        memcpy(vendor_data_1->vendor_oui, &vendor_oui, sizeof(vendor_oui));
        vendor_data_1->vendor_oui_type = 0xFF;
        ret = esp_wifi_set_vendor_ie(true, WIFI_VND_IE_TYPE_PROBE_REQ, WIFI_VND_IE_ID_0, vendor_data_1);
        if (ret != ESP_OK)
        {
          printf("Failed to set vendor IE, ret: %u\n", ret);
        }
        free(vendor_data_1);

        ret = esp_wifi_set_vendor_ie(false, WIFI_VND_IE_TYPE_PROBE_REQ, WIFI_VND_IE_ID_1, NULL);
        auto *vendor_data_2 = (vendor_ie_data_t *)malloc(sizeof(vendor_ie_data_t) + strlen(data));
        vendor_data_2->element_id = WIFI_VENDOR_IE_ELEMENT_ID;
        vendor_data_2->length = strlen(data) + 4;
        memcpy(vendor_data_2->payload, data, strlen(data));
        memcpy(vendor_data_2->vendor_oui, &vendor_oui, sizeof(vendor_oui));
        vendor_data_2->vendor_oui_type = 0xFF;
        ret = esp_wifi_set_vendor_ie(true, WIFI_VND_IE_TYPE_PROBE_REQ, WIFI_VND_IE_ID_1, vendor_data_2);
        if (ret != ESP_OK)
        {
          printf("Failed to set vendor IE, ret: %u\n", ret);
        }
        free(vendor_data_2);

        ack_sum = 0;
        Scan_Done_Flag = false;

        gettimeofday(&data_tx_tv, NULL);
        printf("dataStuffDoneTimestamp (in ms): %012u%06u\n", (unsigned int)data_tx_tv.tv_sec, (unsigned int)data_tx_tv.tv_usec);

        if (effort == 3)
        {
          if (broadcastUDP)
          {
            gettimeofday(&data_tx_tv, NULL);
            printf("fullScanBeginTimestamp (in ms): %012u%06u\n", (unsigned int)data_tx_tv.tv_sec, (unsigned int)data_tx_tv.tv_usec);
            ret = wifi_startScanner(false, false, true, NULL, NULL, 0, max_ms_per_chan);
            gettimeofday(&data_tx_tv, NULL);
            printf("fullScanDoneTimestamp (in ms): %012u%06u\n", (unsigned int)data_tx_tv.tv_sec, (unsigned int)data_tx_tv.tv_usec);
          }
          else
          {
            // MAC address of AP Server.
            uint8_t APbssid[6] = {0x04, 0xF0, 0x21, 0x64, 0xBB, 0x73};
            // SSID of AP Server.
            uint8_t APssid[33] = {0x4f, 0x70, 0x65, 0x6e, 0x57, 0x72, 0x74, 0x5f, 0x34, 0x30, 0x34};
            // channel of AP Server.
            uint8_t APchannel = 1;
            gettimeofday(&data_tx_tv, NULL);
            printf("targetScanBeginTimestamp (in ms): %012u%06u\n", (unsigned int)data_tx_tv.tv_sec, (unsigned int)data_tx_tv.tv_usec);
            ret = wifi_startScanner(false, false, true, APssid, APbssid, APchannel, max_ms_per_chan);
            gettimeofday(&data_tx_tv, NULL);
            printf("targetScanDoneTimestamp (in ms): %012u%06u\n", (unsigned int)data_tx_tv.tv_sec, (unsigned int)data_tx_tv.tv_usec);
          }
        }
        else
        {
          if (!APmsg_vaild)
          {
            gettimeofday(&data_tx_tv, NULL);
            printf("fullScanBeginTimestamp (in ms): %012u%06u\n", (unsigned int)data_tx_tv.tv_sec, (unsigned int)data_tx_tv.tv_usec);
            ret = wifi_startScanner(false, false, true, NULL, NULL, 0, max_ms_per_chan);
            gettimeofday(&data_tx_tv, NULL);
            printf("fullScanDoneTimestamp (in ms): %012u%06u\n", (unsigned int)data_tx_tv.tv_sec, (unsigned int)data_tx_tv.tv_usec);
            if (getAPmsg())
              APmsg_vaild = true;
          }
          else
          {
            printf("Target: APssid:%s Channel:%d\n", APssid, APchannel);
            // gettimeofday(&data_tx_tv, NULL);
            // printf("targetScanBeginTimestamp (in ms): %012u%06u\n", (unsigned int)data_tx_tv.tv_sec, (unsigned int)data_tx_tv.tv_usec);
            ret = wifi_startScanner(false, false, false, APssid, APbssid, APchannel, max_ms_per_chan);
            while (!Scan_Done_Flag)
            {
              // delay_ms(1);
              // esp_task_wdt_reset();
            }
            // gettimeofday(&data_tx_tv, NULL);
            // printf("targetScanDoneTimestamp (in ms): %012u%06u\n", (unsigned int)data_tx_tv.tv_sec, (unsigned int)data_tx_tv.tv_usec);

            if (ack_sum < 1)
            { // Didn't receive an ACK.
              printf("fast retry!\n");
              // delay_ms(10);
              Scan_Done_Flag = false;
              ret = wifi_startScanner(false, false, false, APssid, APbssid, APchannel, max_ms_per_chan);
              while (!Scan_Done_Flag)
              {
                // delay_ms(1);
                // esp_task_wdt_reset();
              }
            }
          }
        }

        if (ret != 0)
        { // scan request send failed.
          printf("Scan failed with %d.\n", ret);
          scan_retries_left--;

          if (scan_retries_left > 0)
          {
            driverError++;
            // Sleep for 1s before doing next scan.
            printf("%d retries left. Will retry after 1s. Driver error\n", scan_retries_left);
            delay_ms(wait_time_ms);
          }
          else
          {
            break;
          }
        }
        else
        { // scan request send done.
          totalPacketsGenerated++;
          scan_retries_left = max_scan_retry_times;
          if (ack_sum < 1)
          { // Didn't receive an ACK.

            packetLossCount++;

            printf("Error: PROBE_RESP returned %d .\n", ack_sum);
            // Retry only if it is guaranteed delivery effort.
            if (effort == 2)
            {
              ack_retries_left--;

              if (ack_retries_left > 0)
              {
                // Wait for 1 seconds before sending new scan request.
                printf("%d retries left. Will retry after 1s.\n", ack_retries_left);
                delay_ms(wait_time_ms);
              }
              else
              {
                APmsg_vaild = false;
                break;
              }
            }
            else
            { // Don't retry for best delivery effort.
              printf("Will not retry since it is best delivery effort or UDP delivery effort...\n");
              seq_num += 1;
              // APmsg_vaild = false;
              printf("After break");
              break;
            }
          }
          else
          {
            printf("PROBE_RESP returned %d .\n", ack_sum);
            // Received an ACK.
            printf("Expected ACK: %d\n", seq_num);
            printf("Received ACK: %d\n", ack_seq_num);
            // Invalid ACK. Retry.
            if (ack_seq_num == -1 || ack_seq_num != seq_num)
            {

              packetLossCount++;

              // Retry only if it is guaranteed delivery effort.
              if (effort == 2)
              {
                ack_retries_left--;
                printf("Invalid received ACK.\n");

                if (ack_retries_left > 0)
                {
                  printf("%d retries left. Will retry after 1s.\n", ack_retries_left);
                  delay_ms(wait_time_ms);
                }
                else
                {
                  break;
                }
              }
              else
              { // Don't retry for best delivery effort.
                printf("Will not retry since it is best delivery effort...\n");
                seq_num++;
                printf("After break");
                break;
              }
            }
            else
            { // Everything went well. Scan and ACK flow completed.
              successPacketcount++;
              printf("ACK received successfully.\n\nWaiting for 1s before sending more data.\n");
              seq_num++;
              ack_retries_left = max_ack_retry_times;
              break;
            }
          }
        }
      }

      free(data);

      if (scan_retries_left == 0)
      {
        printf("No more retries left for scanning. Exiting...\n");
        break;
      }
      else if (ack_retries_left == 0)
      {
        printf("No more retries left for getting ACK from an AP. Exiting...\n");
        break;
      }
      else
      { // Everything went well
        // Sleep for 1 second before sending more data.
        printf("\nGoing to sleep for 1s before sending new scan request.\n");
        if (len_data_already_stuffed != len_data_to_stuff)
        {
          delay_ms(wait_time_ms);
        }
      }
    }

    free(data_to_stuff);

    currentTime = get_usecs();
    double duration = secondsElapsed(startTime, currentTime);
    // printf("\nDuration: %f\n", duration);
    // printf("Total packets generated= %d\n", totalPacketsGenerated);
    // printf("packetSuccess= %d\n", successPacketcount);
    // printf("packetLoss= %d\n", packetLossCount);
    // printf("driverError= %d\n", driverError);
    // heap_caps_print_heap_info(MALLOC_CAP_8BIT);
    printf("Time: %f Rate: %d/%d\n", duration, successPacketcount, totalPacketsGenerated);
    if (sleep_time_ms >= 100)
    {
      ESP_ERROR_CHECK(esp_wifi_stop());
      delay_ms(100);
      ESP_ERROR_CHECK(esp_sleep_enable_timer_wakeup(sleep_time_ms * 1000));
      ESP_ERROR_CHECK(esp_light_sleep_start());
      ESP_ERROR_CHECK(esp_wifi_start());
      delay_ms(100);
    }
    else
      delay_ms(sleep_time_ms);
  }
  vTaskDelete(NULL);
}

void app_main(void)
{
  delay_ms(3000); // wait serial connect
  wifi_init();
  // xTaskCreate(TempSensor, "temp", 2048, NULL, 3, NULL);
  // xTaskCreate(DHT11TempSenor, "temp", 2048, NULL, 3, NULL);
  delay_ms(random(800)); // random delay
  xTaskCreate(TransTask, "wifi_iot", 4096, NULL, 5, NULL);
}
